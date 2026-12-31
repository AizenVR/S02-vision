#pragma once
// External 3D mesh geometry adapted from Curtis' overlay-only chams approach.
// Uses confirmed VISION rig poses; never changes Unity materials or shaders.
#include "rig_snapshot.hpp"
#include <array>
#include <algorithm>
#include <cmath>
#include <vector>
namespace vision_chams_mesh {
struct Triangle { Vector3 a{},b{},c{},normal{}; };
inline Vector3 sub(Vector3 a,Vector3 b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
inline Vector3 add(Vector3 a,Vector3 b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
inline Vector3 mul(Vector3 a,float s) { return {a.x*s,a.y*s,a.z*s}; }
inline Vector3 cross(Vector3 a,Vector3 b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
inline float norm(Vector3 v) {return std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);}
inline bool finite(Vector3 v) {return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
inline bool unit(Vector3& v) {float n=norm(v);if (!std::isfinite(n)||n<.00001f)return false;v=mul(v,1.f/n);return true;}
inline void append_limb(std::vector<Triangle>& out,Vector3 a,Vector3 b,float radius,int sides=6) {
    Vector3 axis=sub(b,a);
    if (!finite(a)||!finite(b)||!unit(axis)||!(radius>.001f&&radius<.5f)||sides<3||sides>16)return;
    Vector3 basis=cross(axis,{0,1,0});
    if (!unit(basis)) {basis=cross(axis,{1,0,0});if(!unit(basis))return;}
    Vector3 tangent=cross(axis,basis);
    const float step=6.2831853071795864769f/float(sides);
    for(int i=0;i<sides;++i) {
        auto offset=[&](int n){float t=step*float(n);return mul(add(mul(basis,std::cos(t)),mul(tangent,std::sin(t))),radius);};
        Vector3 v0=add(a,offset(i)),v1=add(b,offset(i));
        Vector3 v2=add(a,offset(i+1)),v3=add(b,offset(i+1));
        Vector3 face=cross(sub(v2,v0),sub(v1,v0));
        if(!unit(face))continue;
        out.push_back({v0,v1,v2,face});
        out.push_back({v1,v3,v2,face});
    }
}
inline void append_sphere(std::vector<Triangle>& out, Vector3 center, float radius,
                          int slices = 8, int stacks = 5) {
    if (!finite(center) || radius <= 0.f || radius >= .5f) return;
    constexpr float pi = 3.14159265358979323846f;
    for (int v = 0; v < stacks; ++v) {
        const float p0 = -pi * .5f + pi * float(v) / float(stacks);
        const float p1 = -pi * .5f + pi * float(v + 1) / float(stacks);
        for (int h = 0; h < slices; ++h) {
            const float a0 = 2.f * pi * float(h) / float(slices);
            const float a1 = 2.f * pi * float(h + 1) / float(slices);
            auto point = [&](float p, float a) {
                return add(center, mul({std::cos(p) * std::cos(a), std::sin(p),
                                        std::cos(p) * std::sin(a)}, radius));
            };
            const Vector3 a = point(p0, a0), b = point(p0, a1);
            const Vector3 c = point(p1, a0), d = point(p1, a1);
            auto add_face = [&](Vector3 x, Vector3 y, Vector3 z) {
                Vector3 n = cross(sub(y, x), sub(z, x));
                if (unit(n)) out.push_back({x, y, z, n});
            };
            add_face(a, b, c);
            add_face(b, d, c);
        }
    }
}
inline std::vector<Triangle> build(const rig_snapshot::Pose& pose) {
    std::vector<Triangle> triangles;
    auto check = pose;
    if (!rig_snapshot::drawable(rig_snapshot::retain_connected(check))) return triangles;
    int valid_links=0;
    for(const auto& link:rig_snapshot::links)if(rig_snapshot::link_valid(check,link))++valid_links;
    if(valid_links<4)return triangles;
    triangles.reserve(static_cast<size_t>(valid_links)*12);
    for(const auto& link:rig_snapshot::links)if(rig_snapshot::link_valid(check,link)) {
        float radius=.075f;
        if(link.a==0||link.a==7||link.a==8||link.a==9||link.a==54)radius=.13f;
        else if(link.a==10)radius=.105f;
        else if(link.a==1||link.a==2)radius=.11f;
        else if(link.a==3||link.a==4)radius=.08f;
        else if(link.a==15||link.a==16)radius=.045f;
        append_limb(triangles,check.points[link.a],check.points[link.b],radius);
    }
    if (check.valid[10]) append_sphere(triangles, check.points[10], .115f);
    return triangles;
}
} // namespace vision_chams_mesh
