#pragma once
#include <array>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include "../other/vector3.h"

namespace rig_snapshot {
// Unity HumanBodyBones enum. Only actual sampled points are marked valid.
constexpr int kBoneCount = 55;
struct Pose {
    std::array<Vector3, kBoneCount> points{};
    std::array<bool, kBoneCount> valid{};
    long long sampled_ms{};
};
struct Link { int a, b; int skip_if=-1; int also_skip_if=-1; int third_skip_if=-1; };
inline constexpr Link links[] = {
    {10,9},{9,54},{54,8},{8,7},{7,0},
    {9,8,54},{10,54,9},{10,8,9,54},
    {54,7,8},{9,7,54,8},{10,7,9,8,54},{8,0,7},
    {54,11},{54,12},{8,11,54},{8,12,54},
    {11,13},{12,14},{54,13,11},{54,14,12},
    {8,13,11,54},{8,14,12,54},
    {7,13,8,54},{7,14,8,54},
    {13,15},{15,17},{14,16},{16,18},
    {0,1},{1,3},{3,5},{5,19},
    {0,2},{2,4},{4,6},{6,20}
};
inline bool link_valid(const Pose& p, Link l) noexcept {
    if (!p.valid[l.a] || !p.valid[l.b]) return false;
    if ((l.skip_if>=0 && p.valid[l.skip_if]) ||
        (l.also_skip_if>=0 && p.valid[l.also_skip_if]) ||
        (l.third_skip_if>=0 && p.valid[l.third_skip_if])) return false;
    const auto& a=p.points[l.a]; const auto& b=p.points[l.b];
    const float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;
    const float d=x*x+y*y+z*z;
    return std::isfinite(d) && d>0.000001f && d<2.25f;
}
inline int count_links(const Pose& p) noexcept {
    int n=0; for(auto l:links) if(link_valid(p,l)) ++n; return n;
}
// Validate an actual connected portion of the rig. A single head/hips
// distance is not a skeleton, and disconnected points must never be drawn.
struct Coverage { int points{}, links{}, central{}; };
inline constexpr int central_bones[] = {0,7,8,54,9,10};
inline bool central(int i) noexcept {
    for(int b:central_bones) if(i==b) return true;
    return false;
}
inline Coverage retain_connected(Pose& p) noexcept {
    std::array<bool,kBoneCount> best{};
    Coverage result{};
    std::array<bool,kBoneCount> visited{};
    for(int start:central_bones) {
        if(!p.valid[start] || visited[start]) continue;
        std::array<bool,kBoneCount> seen{};
        seen[start]=true;
        bool changed=true;
        while(changed) {
            changed=false;
            for(auto l:links) if(link_valid(p,l) && seen[l.a]!=seen[l.b]) {
                seen[l.a]=seen[l.b]=true; changed=true;
            }
        }
        Coverage c{};
        for(int i=0;i<kBoneCount;++i) if(seen[i]) { visited[i]=true; ++c.points; if(central(i)) ++c.central; }
        for(auto l:links) if(seen[l.a] && seen[l.b] && link_valid(p,l)) ++c.links;
        if(c.central>=2 && (c.points>result.points || (c.points==result.points && c.links>result.links))) {
            best=seen; result=c;
        }
    }
    for(int i=0;i<kBoneCount;++i) p.valid[i]=best[i];
    return result;
}
inline bool drawable(Coverage c) noexcept { return c.points>=5 && c.links>=4 && c.central>=2; }
struct BoneChoice { int id; const char* label; };
inline constexpr BoneChoice bone_choices[] = {
    {10,"Cabeca"},{9,"Pescoco"},{8,"Peito"},{7,"Coluna"},{0,"Quadril"},
    {54,"Peito superior"},{11,"Ombro esquerdo"},{12,"Ombro direito"},
    {13,"Braco esquerdo"},{14,"Braco direito"},{15,"Antebraco esquerdo"},{16,"Antebraco direito"},
    {17,"Mao esquerda"},{18,"Mao direita"},{1,"Coxa esquerda"},{2,"Coxa direita"},
    {3,"Perna esquerda"},{4,"Perna direita"},{5,"Pe esquerdo"},{6,"Pe direito"},
    {19,"Dedos pe esquerdo"},{20,"Dedos pe direito"}
};
inline constexpr int kChoiceCount=sizeof(bone_choices)/sizeof(bone_choices[0]);
inline int choice_id(int index) noexcept {
    return bone_choices[std::clamp(index,0,kChoiceCount-1)].id;
}
inline bool point(const Pose& pose,int id,Vector3& out) noexcept {
    if(id<0 || id>=kBoneCount || !pose.valid[id]) return false;
    const auto& p=pose.points[id];
    if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)) return false;
    out=p; return true;
}
inline bool wanted(int id) noexcept {
    for (auto l : links) if (l.a==id || l.b==id) return true;
    return false;
}
}
