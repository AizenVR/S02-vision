
// ================================================================================
// Verified source from @imguisource_bot
// Main chat/ch: @ImGui_Source_FIXNEY (ImGui Source)
// Reserve: @il2cpp_src (shit src 🧨)
// ================================================================================

#pragma once
#include "projection.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <numeric>
#include <unordered_map>
#include <vector>

namespace collider_geometry {
struct bounds {
    Vector3 lo{1e30f,1e30f,1e30f},hi{-1e30f,-1e30f,-1e30f};
    void add(const Vector3& p) {
        lo.x=std::min(lo.x,p.x);lo.y=std::min(lo.y,p.y);lo.z=std::min(lo.z,p.z);
        hi.x=std::max(hi.x,p.x);hi.y=std::max(hi.y,p.y);hi.z=std::max(hi.z,p.z);
    }
    void add(const bounds& b){add(b.lo);add(b.hi);}
    float distance_squared(const Vector3& p) const {
        float d=0;for(int a=0;a<3;++a){const float v=(&p.x)[a];const float t=std::max({(&lo.x)[a]-v,0.f,v-(&hi.x)[a]});d+=t*t;}return d;
    }
};
struct focus_regions {
    bool enabled=false;float radius=8.f;std::vector<Vector3> centers;
    bool valid()const{return std::isfinite(radius)&&radius>0;}
    bool accepts(const bounds& box)const{
        if(!enabled)return true;if(!valid())return false;
        for(const auto& c:centers)if(projection_math::finite_position(c)&&box.distance_squared(c)<=radius*radius)return true;
        return false;
    }
    float opacity(const Vector3& p)const{
        if(!enabled)return 1.f;if(!valid())return 0.f;float d=radius;
        for(const auto& c:centers)if(projection_math::finite_position(c))d=std::min(d,Vector3::Magnitude(p-c));
        const float t=std::clamp((radius-d)/(radius*.35f),0.f,1.f);return t*t*(3-2*t);
    }
    template<class Visit>void segments(const Vector3& a,const Vector3& b,Visit visit)const{
        if(!projection_math::finite_position(a)||!projection_math::finite_position(b))return;
        if(!enabled){visit(a,b,1.f);return;}if(!valid())return;
        std::array<std::pair<float,float>,32> intervals{};size_t count=0;
        const auto delta=b-a;const float length2=Vector3::Dot(delta,delta);if(length2<1e-10f)return;
        for(const auto& c:centers){if(count==intervals.size())break;if(!projection_math::finite_position(c))continue;
            const auto q=a-c;const float along=Vector3::Dot(q,delta),discriminant=along*along-length2*(Vector3::Dot(q,q)-radius*radius);
            if(discriminant<0)continue;const float root=std::sqrt(discriminant),lo=std::max(0.f,(-along-root)/length2),hi=std::min(1.f,(-along+root)/length2);
            if(hi>lo)intervals[count++]={lo,hi};
        }
        std::sort(intervals.begin(),intervals.begin()+count);
        for(size_t i=0;i<count;){float lo=intervals[i].first,hi=intervals[i++].second;
            while(i<count&&intervals[i].first<=hi){hi=std::max(hi,intervals[i].second);++i;}
            const auto start=a+delta*lo,end=a+delta*hi;visit(start,end,opacity((start+end)*.5f));
        }
    }
};
struct node {bounds box;uint32_t first=0,count=0,left=0,right=0;};
struct tree {
    std::vector<node> nodes;
    std::vector<uint32_t> order;
    uint32_t split(const std::vector<bounds>& boxes,uint32_t first,uint32_t count) {
        const uint32_t id=uint32_t(nodes.size());nodes.emplace_back();
        bounds box,centers;
        for(uint32_t i=first;i<first+count;++i){const auto& b=boxes[order[i]];box.add(b);centers.add((b.lo+b.hi)*.5f);}
        nodes[id].box=box;
        if(count<=24){nodes[id].first=first;nodes[id].count=count;return id;}
        const Vector3 extent=centers.hi-centers.lo;
        const int axis=extent.x>extent.y?(extent.x>extent.z?0:2):(extent.y>extent.z?1:2);
        const uint32_t mid=first+count/2;
        std::nth_element(order.begin()+first,order.begin()+mid,order.begin()+first+count,[&](uint32_t a,uint32_t b){
            const float ca=(&boxes[a].lo.x)[axis]+(&boxes[a].hi.x)[axis],cb=(&boxes[b].lo.x)[axis]+(&boxes[b].hi.x)[axis];
            return ca==cb?a<b:ca<cb;
        });
        const auto left=split(boxes,first,mid-first),right=split(boxes,mid,first+count-mid);
        nodes[id].left=left;nodes[id].right=right;return id;
    }
    void build(const std::vector<bounds>& boxes) {
        nodes.clear();order.resize(boxes.size());std::iota(order.begin(),order.end(),0u);
        if(!boxes.empty()){nodes.reserve(boxes.size()/8+1);split(boxes,0,uint32_t(boxes.size()));}
    }
    template<class Accept,class Visit> void walk(Accept accept,Visit visit) const {
        if(nodes.empty())return;
        // Median subdivision of a uint32 item count has depth below 32.
        std::array<uint32_t,64> stack{};size_t top=0;stack[top++]=0;
        while(top){const auto& n=nodes[stack[--top]];if(!accept(n.box))continue;
            if(n.count){for(uint32_t i=n.first;i<n.first+n.count;++i)visit(order[i]);}
            else {stack[top++]=n.right;stack[top++]=n.left;}
        }
    }
};
struct edge {Vector3 a,b;bounds box;};
struct vertex_key {
    int64_t x,y,z;
    bool operator==(const vertex_key& b)const{return x==b.x&&y==b.y&&z==b.z;}
};
struct vertex_hash {size_t operator()(const vertex_key& p)const {
    return size_t(uint64_t(p.x)*0x9e3779b185ebca87ULL ^ uint64_t(p.y)*0xc2b2ae3d27d4eb4fULL ^ uint64_t(p.z)*0x165667b19e3779f9ULL);
}};
template<class Tri> std::vector<edge> contours(const std::vector<Tri>& triangles) {
    std::unordered_map<vertex_key,uint32_t,vertex_hash> ids;
    std::vector<Vector3> vertices;
    struct shared {Vector3 normal;uint32_t count=0;bool crease=false;};
    std::unordered_map<uint64_t,shared> links;
    ids.reserve(triangles.size());links.reserve(triangles.size()*2);
    auto vertex=[&](const Vector3& p){
        const vertex_key key{std::llround(double(p.x)*10000),std::llround(double(p.y)*10000),std::llround(double(p.z)*10000)};
        auto [it,added]=ids.emplace(key,uint32_t(vertices.size()));if(added)vertices.push_back(p);return it->second;
    };
    for(const auto& tri:triangles){
        if(!projection_math::finite_position(tri.v1)||!projection_math::finite_position(tri.v2)||!projection_math::finite_position(tri.v3))continue;
        Vector3 normal=Vector3::Cross(tri.v2-tri.v1,tri.v3-tri.v1);const float length=Vector3::Magnitude(normal);
        if(length<1e-8f)continue;normal=normal/length;
        const uint32_t v[]={vertex(tri.v1),vertex(tri.v2),vertex(tri.v3)};
        for(int i=0;i<3;++i){const auto a=std::min(v[i],v[(i+1)%3]),b=std::max(v[i],v[(i+1)%3]);if(a==b)continue;
            auto& link=links[(uint64_t(a)<<32)|b];
            if(!link.count)link.normal=normal;
            // Opposite winding on the same flat surface must not restore its diagonal.
            else if(std::fabs(Vector3::Dot(link.normal,normal))<.9999f)link.crease=true;
            ++link.count;
        }
    }
    std::vector<uint64_t> keys;keys.reserve(links.size());
    for(const auto& [key,link]:links)if(link.count==1||link.crease)keys.push_back(key);
    std::sort(keys.begin(),keys.end());
    std::vector<edge> output;output.reserve(keys.size());
    for(auto key:keys){edge e{vertices[uint32_t(key>>32)],vertices[uint32_t(key)],{}};e.box.add(e.a);e.box.add(e.b);output.push_back(e);}
    return output;
}
struct line_projector {
    matrix clip{};std::array<Vector4,6> planes{};float width,height;bool valid;
    line_projector(const matrix& view,const matrix& lens,float w,float h):width(w),height(h),valid(w>0&&h>0&&std::isfinite(w)&&std::isfinite(h)) {
        const float* v=&view.m11;float* c=&clip.m11;
        for(int i=0;i<4;++i){const auto column=projection_math::multiply(lens,Vector4(v[i*4],v[i*4+1],v[i*4+2],v[i*4+3]));c[i*4]=column.x;c[i*4+1]=column.y;c[i*4+2]=column.z;c[i*4+3]=column.w;}
        const Vector4 x(clip.m11,clip.m21,clip.m31,clip.m41),y(clip.m12,clip.m22,clip.m32,clip.m42),q(clip.m14,clip.m24,clip.m34,clip.m44);
        auto combine=[](Vector4 a,Vector4 b,float sign){return Vector4(a.x+sign*b.x,a.y+sign*b.y,a.z+sign*b.z,a.w+sign*b.w);};
        planes[0]=combine(q,x,1);planes[1]=combine(q,x,-1);planes[2]=combine(q,y,1);planes[3]=combine(q,y,-1);
        planes[4]=q;planes[4].w-=.0001f;planes[5]=Vector4(-view.m13,-view.m23,-view.m33,-view.m43-.03001f);
        for(float f:std::array<float,16>{clip.m11,clip.m12,clip.m13,clip.m14,clip.m21,clip.m22,clip.m23,clip.m24,clip.m31,clip.m32,clip.m33,clip.m34,clip.m41,clip.m42,clip.m43,clip.m44})valid=valid&&std::isfinite(f);
    }
    static float eval(const Vector4& plane,const Vector3& p){return plane.x*p.x+plane.y*p.y+plane.z*p.z+plane.w;}
    bool visible(const bounds& b)const {
        if(!valid)return false;
        for(const auto& p:planes)if(eval(p,Vector3(p.x>=0?b.hi.x:b.lo.x,p.y>=0?b.hi.y:b.lo.y,p.z>=0?b.hi.z:b.lo.z))<0)return false;
        return true;
    }
    bool segment(const Vector3& a,const Vector3& b,float& x1,float& y1,float& x2,float& y2)const {
        if(!valid||!projection_math::finite_position(a)||!projection_math::finite_position(b))return false;
        float lo=0,hi=1;
        for(const auto& p:planes){const float f=eval(p,a),g=eval(p,b);if(f<0&&g<0)return false;
            if(f<0)lo=std::max(lo,f/(f-g));else if(g<0)hi=std::min(hi,f/(f-g));if(lo>hi)return false;}
        const auto point=[&](float t,float& x,float& y){const auto p=a+(b-a)*t;const auto q=projection_math::multiply(clip,Vector4(p.x,p.y,p.z,1));
            if(q.w<=0||!std::isfinite(q.w))return false;x=std::clamp((q.x/q.w+1)*.5f*width,0.f,width);y=std::clamp((1-q.y/q.w)*.5f*height,0.f,height);return std::isfinite(x)&&std::isfinite(y);};
        return point(lo,x1,y1)&&point(hi,x2,y2);
    }
};
}
