#pragma once
// Read-only ESP geometry adapted to AL's verified rig and camera snapshots.
// Reference concepts: Wolsaw screen-space presentation and S projected geometry.
// No target addresses or memory access belongs in this module.
#include "rig_snapshot.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace esp_reference_geometry {
struct Point { float x{}, y{}; };
struct Segment { Point a{}, b{}; };
struct Arrow { Point tip{}, left{}, right{}, label{}; };
struct Edge { int a{}, b{}; };
inline constexpr std::array<Edge,12> kBoxEdges{{
    {0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},
    {0,4},{1,5},{2,6},{3,7}
}};

inline bool finite(const Vector3& p) noexcept {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
           std::fabs(p.x)<100000.f && std::fabs(p.y)<100000.f && std::fabs(p.z)<100000.f;
}
inline bool valid_viewport(float w, float h) noexcept {
    return std::isfinite(w) && std::isfinite(h) && w>=100.f && h>=100.f &&
           w<=16384.f && h<=16384.f;
}
template<class Matrix>
inline Vector4 multiply(const Matrix& m, const Vector4& v) noexcept {
    return Vector4(m.m11*v.x+m.m21*v.y+m.m31*v.z+m.m41*v.w,
                   m.m12*v.x+m.m22*v.y+m.m32*v.z+m.m42*v.w,
                   m.m13*v.x+m.m23*v.y+m.m33*v.z+m.m43*v.w,
                   m.m14*v.x+m.m24*v.y+m.m34*v.z+m.m44*v.w);
}
inline bool clip_screen(Point& a, Point& b, float width, float height) noexcept {
    if(!valid_viewport(width,height) || !std::isfinite(a.x) || !std::isfinite(a.y) ||
       !std::isfinite(b.x) || !std::isfinite(b.y)) return false;
    const float dx=b.x-a.x, dy=b.y-a.y;
    float first=0.f, last=1.f;
    const auto clip=[&](float p, float q) noexcept {
        if(std::fabs(p)<1.e-7f) return q>=0.f;
        const float t=q/p;
        if(p<0.f) { if(t>last) return false; first=std::max(first,t); }
        else { if(t<first) return false; last=std::min(last,t); }
        return true;
    };
    if(!clip(-dx,a.x)||!clip(dx,width-a.x)||!clip(-dy,a.y)||!clip(dy,height-a.y)) return false;
    const Point origin=a;
    a={origin.x+first*dx,origin.y+first*dy};
    b={origin.x+last*dx,origin.y+last*dy};
    return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(b.x)&&std::isfinite(b.y);
}
// Segment projection shared by ordinary and cached skeleton geometry.
// Inputs are already in camera space; clipping and raster coordinates are
// identical to the original world-space segment() implementation.
template<class Matrix>
inline bool segment_eye(const Vector4& start_eye, const Vector4& end_eye,
                        const Matrix& projection, float width, float height,
                        Segment& out) noexcept {
    out={};
    if (!valid_viewport(width,height)) return false;
    Vector4 ca=start_eye, cb=end_eye;
    if (!std::isfinite(ca.x) || !std::isfinite(ca.y) || !std::isfinite(ca.z) ||
        !std::isfinite(cb.x) || !std::isfinite(cb.y) || !std::isfinite(cb.z)) return false;
    constexpr float near_z=-.031f;
    if(ca.z>near_z && cb.z>near_z) return false;
    if(ca.z>near_z || cb.z>near_z) {
        const float dz=cb.z-ca.z;
        if(std::fabs(dz)<1.e-7f) return false;
        const float t=(near_z-ca.z)/dz;
        if(t<0.f||t>1.f) return false;
        const Vector4 cut(ca.x+(cb.x-ca.x)*t,ca.y+(cb.y-ca.y)*t,near_z,1.f);
        if(ca.z>near_z) ca=cut; else cb=cut;
    }
    const auto screen=[&](const Vector4& point, Point& p) noexcept {
        const Vector4 clip=multiply(projection,point);
        if(!std::isfinite(clip.w)||clip.w<=1.e-4f) return false;
        p={(clip.x/clip.w+1.f)*width*.5f,(1.f-clip.y/clip.w)*height*.5f};
        return std::isfinite(p.x)&&std::isfinite(p.y);
    };
    Point start{}, end{};
    if(!screen(ca,start)||!screen(cb,end)||!clip_screen(start,end,width,height)) return false;
    out={start,end};
    return true;
}

template<class Matrix>
inline bool segment(const Vector3& a, const Vector3& b, const Matrix& view,
                    const Matrix& projection, float width, float height, Segment& out) noexcept {
    out={};
    if(!finite(a)||!finite(b)||!valid_viewport(width,height)) return false;
    const Vector4 ca=multiply(view,Vector4(a.x,a.y,a.z,1.f));
    const Vector4 cb=multiply(view,Vector4(b.x,b.y,b.z,1.f));
    return segment_eye(ca,cb,projection,width,height,out);
}

struct PreparedRig {
    std::array<Vector4,rig_snapshot::kBoneCount> eye{};
    std::array<bool,rig_snapshot::kBoneCount> valid{};
};
// Transform each endpoint that actually belongs to a drawable skeleton link
// exactly once per frame. The matrices/pose are frame-local, not persistent.
template<class Matrix>
inline PreparedRig prepare_linked_rig(const rig_snapshot::Pose& pose,
                                      const Matrix& view) noexcept {
    PreparedRig out{};
    std::array<bool,rig_snapshot::kBoneCount> needed{};
    for (const auto link:rig_snapshot::links)
        if (rig_snapshot::link_valid(pose,link))
            needed[link.a]=needed[link.b]=true;
    for (int id=0;id<rig_snapshot::kBoneCount;++id) if (needed[id]) {
        const Vector3& p=pose.points[id];
        if (!finite(p)) continue;
        out.eye[id]=multiply(view,Vector4(p.x,p.y,p.z,1.f));
        out.valid[id]=std::isfinite(out.eye[id].x) &&
                      std::isfinite(out.eye[id].y) && std::isfinite(out.eye[id].z);
    }
    return out;
}

template<class Matrix>
inline bool offscreen(const Vector3& pos, const Matrix& view, const Matrix& projection,
                      float width, float height, float radius_percent, Arrow& out) noexcept {
    out={};
    if(!finite(pos)||!valid_viewport(width,height)||!std::isfinite(radius_percent)||
       !std::isfinite(projection.m11)||!std::isfinite(projection.m22)||
       projection.m11<=0.f||projection.m22<=0.f) return false;
    const Vector4 eye=multiply(view,Vector4(pos.x,pos.y,pos.z,1.f));
    if(!std::isfinite(eye.x)||!std::isfinite(eye.y)||!std::isfinite(eye.z)) return false;
    if(eye.z<=-.031f) {
        const Vector4 clip=multiply(projection,eye);
        if(std::isfinite(clip.w)&&clip.w>1.e-4f) {
            const float x=(clip.x/clip.w+1.f)*width*.5f;
            const float y=(1.f-clip.y/clip.w)*height*.5f;
            if(std::isfinite(x)&&std::isfinite(y)&&x>=0.f&&x<=width&&y>=0.f&&y<=height)
                return false;
        }
    }
    float dx=eye.x*projection.m11*width;
    float dy=-eye.y*projection.m22*height;
    // A rear target has no valid screen projection; keep its horizontal bearing.
    if(eye.z>=-.031f) dy=std::max(dy,std::fabs(eye.z)*projection.m22*height*.5f+1.f);
    const float magnitude=std::hypot(dx,dy);
    if(!std::isfinite(magnitude)||magnitude<1.e-4f) return false;
    dx/=magnitude; dy/=magnitude;
    const float radius=std::clamp(radius_percent,25.f,48.f)*.01f;
    const float size=std::clamp(height/70.f,8.f,18.f);
    const float rx=std::min(width*radius,width*.5f-size-5.f);
    const float ry=std::min(height*radius,height*.5f-size-5.f);
    if(rx<=0.f||ry<=0.f) return false;
    const float divisor=std::sqrt(dx*dx/(rx*rx)+dy*dy/(ry*ry));
    if(!std::isfinite(divisor)||divisor<1.e-6f) return false;
    const float x=width*.5f+dx/divisor, y=height*.5f+dy/divisor;
    out.tip={x+dx*size,y+dy*size};
    out.left={x-dx*size-dy*size*.65f,y-dy*size+dx*size*.65f};
    out.right={x-dx*size+dy*size*.65f,y-dy*size-dx*size*.65f};
    out.label={x-dx*(size+20.f),y-dy*(size+20.f)};
    return true;
}

inline bool oriented_box(const rig_snapshot::Pose& pose, std::array<Vector3,8>& corners) noexcept {
    corners={};
    if(!pose.valid[0]||!pose.valid[10]||!pose.valid[5]||!pose.valid[6]||
       rig_snapshot::count_links(pose)<4) return false;
    const Vector3 origin=pose.points[0];
    if(!finite(origin)) return false;
    Vector3 right(1.f,0.f,0.f);
    if(pose.valid[11]&&pose.valid[12]) right=pose.points[12]-pose.points[11];
    else if(pose.valid[13]&&pose.valid[14]) right=pose.points[14]-pose.points[13];
    right.y=0.f;
    const float horizontal=std::hypot(right.x,right.z);
    if(!std::isfinite(horizontal)) return false;
    if(horizontal>=.01f) right=right/horizontal;
    else right=Vector3(1.f,0.f,0.f);
    const Vector3 forward(-right.z,0.f,right.x);
    float xmin=1.e9f,xmax=-1.e9f,zmin=1.e9f,zmax=-1.e9f,ymin=1.e9f,ymax=-1.e9f;
    constexpr int selected[]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,54};
    for(const int id:selected) if(pose.valid[id]) {
        const auto& p=pose.points[id];
        if(!finite(p)) return false;
        const Vector3 delta=p-origin;
        const float x=Vector3::Dot(delta,right), z=Vector3::Dot(delta,forward);
        xmin=std::min(xmin,x);xmax=std::max(xmax,x);
        zmin=std::min(zmin,z);zmax=std::max(zmax,z);
        ymin=std::min(ymin,delta.y);ymax=std::max(ymax,delta.y+(id==10?.15f:0.f));
    }
    xmin-=.08f;xmax+=.08f;zmin-=.12f;zmax+=.12f;ymin-=.07f;
    if(ymax-ymin<.15f||ymax-ymin>4.f||xmax-xmin>4.f||zmax-zmin>4.f) return false;
    for(int i=0;i<8;++i) {
        const float x=(i==1||i==2||i==5||i==6)?xmax:xmin;
        const float z=(i==2||i==3||i==6||i==7)?zmax:zmin;
        corners[i]=origin+right*x+forward*z+Vector3(0.f,i>=4?ymax:ymin,0.f);
    }
    return true;
}
} // namespace esp_reference_geometry
