#pragma once
// AL 1.0.52: standalone static-mesh ray/triangle intersection.
// No remote function calls and no Unity bridge. Geometry must come from a
// properly aligned collision-only OBJ supplied for the *current* map.
// A missing, incompatible, or not-yet-loaded map yields Unknown (fail-closed).
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <memory>
#include <numeric>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <sys/stat.h>

namespace al_external_raycast {
enum class Result : unsigned char { Unknown=0, Visible=1, Blocked=2 };
enum class State : unsigned char { Unavailable=0, Loading=1, Ready=2, Error=3 };
struct Vec {float x=0,y=0,z=0;};
inline Vec operator+(Vec a,Vec b) {return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Vec operator-(Vec a,Vec b) {return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Vec operator*(Vec a,float k) {return {a.x*k,a.y*k,a.z*k};}
inline float dot(Vec a,Vec b) {return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Vec cross(Vec a,Vec b) {return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline bool finite(Vec a) {return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z);}
inline float axis(Vec a,int i) {return i==0?a.x:i==1?a.y:a.z;}
inline Vec vmin(Vec a,Vec b) {return {std::min(a.x,b.x),std::min(a.y,b.y),std::min(a.z,b.z)};}
inline Vec vmax(Vec a,Vec b) {return {std::max(a.x,b.x),std::max(a.y,b.y),std::max(a.z,b.z)};}
struct Triangle {Vec a,b,c,lo,hi,center;};
struct Node {Vec lo,hi; int left=-1,right=-1; uint32_t first=0,count=0;};
class Mesh {
    std::vector<Vec> vertices_;
    std::vector<Triangle> triangles_;
    std::vector<uint32_t> order_;
    std::vector<Node> nodes_;
    Vec bounds_lo_{}, bounds_hi_{};
    static constexpr uint32_t kMaxVertices=500000, kMaxTriangles=600000;

    static bool box_hit(const Node& b,Vec eye,Vec dir,float length) {
        float t0=0.0f, t1=length;
        for(int i=0;i<3;++i) {
            const float o=axis(eye,i),d=axis(dir,i),lo=axis(b.lo,i),hi=axis(b.hi,i);
            if(std::fabs(d)<1e-8f) {if(o<lo||o>hi) return false;continue;}
            float near=(lo-o)/d,far=(hi-o)/d;
            if(near>far) std::swap(near,far);
            t0=std::max(t0,near);t1=std::min(t1,far);
            if(t0>t1) return false;
        }
        return true;
    }
    static bool tri_hit(const Triangle& t,Vec eye,Vec dir,float length) {
        // Two-sided Moller-Trumbore; only obstacles strictly before the target
        // count, with a small epsilon to ignore contact at the eye/target.
        const Vec u=t.b-t.a,v=t.c-t.a,p=cross(dir,v);
        const float det=dot(u,p);
        if(std::fabs(det)<1e-7f) return false;
        const float inv=1.f/det;
        const Vec s=eye-t.a;
        const float b=dot(s,p)*inv;
        if(b<-1e-5f||b>1.00001f) return false;
        const Vec q=cross(s,u);
        const float c=dot(dir,q)*inv;
        if(c<-1e-5f||b+c>1.00001f) return false;
        const float hit=dot(v,q)*inv;
        return hit>0.02f && hit<length-0.08f;
    }
    int build(uint32_t begin,uint32_t end,int depth) {
        const int idx=int(nodes_.size());nodes_.emplace_back();
        Vec lo={INFINITY,INFINITY,INFINITY},hi={-INFINITY,-INFINITY,-INFINITY};
        Vec clo=lo,chi=hi;
        for(uint32_t i=begin;i<end;++i) {
            const auto& t=triangles_[order_[i]];
            lo=vmin(lo,t.lo);hi=vmax(hi,t.hi);
            clo=vmin(clo,t.center);chi=vmax(chi,t.center);
        }
        nodes_[idx].lo=lo;nodes_[idx].hi=hi;
        const uint32_t count=end-begin;
        if(count<=8 || depth>=36) {nodes_[idx].first=begin;nodes_[idx].count=count;return idx;}
        const Vec span=chi-clo;
        const int dim=span.x>=span.y&&span.x>=span.z?0:(span.y>=span.z?1:2);
        if(axis(span,dim)<1e-5f) {nodes_[idx].first=begin;nodes_[idx].count=count;return idx;}
        const uint32_t mid=begin+count/2;
        std::nth_element(order_.begin()+begin,order_.begin()+mid,order_.begin()+end,
            [&](uint32_t a,uint32_t b){return axis(triangles_[a].center,dim)<axis(triangles_[b].center,dim);});
        const int left=build(begin,mid,depth+1),right=build(mid,end,depth+1);
        nodes_[idx].left=left;nodes_[idx].right=right;
        return idx;
    }
    static bool face_index(const std::string& token,size_t n,uint32_t& out) {
        const size_t slash=token.find('/');
        const std::string part=token.substr(0,slash);
        if(part.empty()) return false;
        char* end=nullptr;
        const long parsed=std::strtol(part.c_str(),&end,10);
        if(!end || *end || parsed==0 || parsed>long(n) || parsed < -long(n)) return false;
        out=uint32_t(parsed>0?parsed-1:long(n)+parsed);
        return true;
    }
public:
    size_t triangles() const {return triangles_.size();}
    Vec min_bound() const {return bounds_lo_;}
    Vec max_bound() const {return bounds_hi_;}
    bool load_obj(const std::string& path,std::string& why) {
        struct stat file{};
        if(::stat(path.c_str(),&file)!=0 || file.st_size<=0 || file.st_size>100LL*1024*1024) {
            why="OBJ missing, empty, or over 100 MiB";return false;
        }
        std::ifstream in(path);
        if(!in) {why="Cannot open OBJ";return false;}
        std::string line;
        while(std::getline(in,line)) {
            if(line.size()>8192) {why="OBJ has an excessive line";return false;}
            if(line.size()<2) continue;
            if(line[0]=='v'&&line[1]==' ') {
                std::istringstream s(line.substr(2));Vec p{};
                if(!(s>>p.x>>p.y>>p.z)||!finite(p)||std::fabs(p.x)>100000||std::fabs(p.y)>100000||std::fabs(p.z)>100000) {
                    why="Invalid OBJ vertex";return false;
                }
                if(vertices_.size()>=kMaxVertices) {why="Vertex limit exceeded";return false;}
                vertices_.push_back(p);
            } else if(line[0]=='f'&&line[1]==' ') {
                std::istringstream s(line.substr(2));std::string entry;
                std::vector<uint32_t> face;
                while(s>>entry) {
                    if(entry[0]=='#') break;
                    if(face.size()>=64) {why="Face exceeds 64 vertices";return false;}
                    uint32_t v=0;
                    if(!face_index(entry,vertices_.size(),v)) {why="Invalid OBJ face index";return false;}
                    face.push_back(v);
                }
                if(face.size()<3) continue;
                for(size_t k=2;k<face.size();++k) {
                    const Vec a=vertices_[face[0]],b=vertices_[face[k-1]],c=vertices_[face[k]];
                    if(dot(cross(b-a,c-a),cross(b-a,c-a))<1e-10f) continue;
                    if(triangles_.size()>=kMaxTriangles) {why="Triangle limit exceeded";return false;}
                    Triangle t{};t.a=a;t.b=b;t.c=c;
                    t.lo=vmin(a,vmin(b,c));t.hi=vmax(a,vmax(b,c));t.center=(a+b+c)*(1.f/3.f);
                    triangles_.push_back(t);
                }
            }
        }
        if(triangles_.empty()) {why="OBJ contains no collision triangles";return false;}
        order_.resize(triangles_.size());std::iota(order_.begin(),order_.end(),0u);
        nodes_.reserve(2*triangles_.size());build(0,uint32_t(triangles_.size()),0);
        bounds_lo_=nodes_[0].lo;bounds_hi_=nodes_[0].hi;
        // Raw OBJ vertex storage no longer needed for queries.
        std::vector<Vec>().swap(vertices_);
        why="ready";
        return true;
    }
    Result query(Vec eye,Vec target) const {
        if(!finite(eye)||!finite(target)||nodes_.empty()) return Result::Unknown;
        // Coordinate system / selected-map mismatch: never declare clear space
        // when a ray is not even within the approximate modelled map.
        const float margin=12.f;
        for(int i=0;i<3;++i) {
            const float low=axis(bounds_lo_,i)-margin,high=axis(bounds_hi_,i)+margin;
            if(axis(eye,i)<low||axis(eye,i)>high||axis(target,i)<low||axis(target,i)>high)
                return Result::Unknown;
        }
        Vec delta=target-eye;
        const float length=std::sqrt(dot(delta,delta));
        if(!std::isfinite(length)||length<0.15f||length>2000.f) return Result::Unknown;
        const Vec dir=delta*(1.f/length);
        // BVH traversal uses a bounded stack (depth <= 36, branch visits <= 37).
        std::array<int,128> stack{};size_t top=0;stack[top++]=0;
        while(top) {
            const Node& n=nodes_[stack[--top]];
            if(!box_hit(n,eye,dir,length)) continue;
            if(n.count) {
                for(uint32_t i=n.first;i<n.first+n.count;++i)
                    if(tri_hit(triangles_[order_[i]],eye,dir,length)) return Result::Blocked;
            } else {
                if(top+2>=stack.size()) return Result::Unknown;
                stack[top++]=n.left;stack[top++]=n.right;
            }
        }
        return Result::Visible;
    }
};
class Client {
    std::atomic<State> state_{State::Unavailable};
    std::thread loader_;
    std::unique_ptr<Mesh> mesh_;
    std::string explanation_="VISION_MAP_COLLIDER_OBJ not set";
    std::string file_;
public:
    Client() {
        const char* env=std::getenv("VISION_MAP_COLLIDER_OBJ");
        if(!env||!*env) env=std::getenv("AL_MAP_COLLIDER_OBJ");
        if(!env||!*env) return;
        file_=env;
        if(file_.size()>1024) {state_.store(State::Error);explanation_="OBJ path too long";return;}
        state_.store(State::Loading);
        loader_=std::thread([this]{
            auto candidate=std::unique_ptr<Mesh>(new Mesh());
            std::string reason;
            if(candidate->load_obj(file_,reason)) {
                mesh_=std::move(candidate);explanation_="ready";
                state_.store(State::Ready,std::memory_order_release);
            } else {
                explanation_=reason;
                state_.store(State::Error,std::memory_order_release);
            }
        });
    }
    ~Client(){if(loader_.joinable()) loader_.join();}
    Client(const Client&)=delete;Client& operator=(const Client&)=delete;
    State state() const {return state_.load(std::memory_order_acquire);}
    const char* reason() const {return state()==State::Loading?"loading map OBJ":explanation_.c_str();}
    const char* path() const {return file_.c_str();}
    size_t triangles() const {return state()==State::Ready?mesh_->triangles():0;}
    Result query(Vec eye,Vec target) const {
        return state()==State::Ready?mesh_->query(eye,target):Result::Unknown;
    }
};
inline Client& client(){static Client c;return c;}
} // namespace al_external_raycast
