
// ================================================================================
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// Telegram Bot: t.me/imguisource_bot
// ImGui Source: t.me/ImGui_Source_FIXNEY
// shit src 🧨: t.me/il2cpp_src
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// ================================================================================

#pragma once
#include "projection.hpp"
#include <array>
#include <cstdint>

namespace aim_visibility {
struct key {
    uint64_t world=0,local=0,object=0,id=0,geometry=0;
    int pid=0;
    uint64_t policy=0,epoch=0;
    bool operator==(const key& b) const {
        return world==b.world&&local==b.local&&object==b.object&&id==b.id&&geometry==b.geometry&&pid==b.pid&&policy==b.policy&&epoch==b.epoch;
    }
};
// Start just behind the eye to catch a surface coincident with the camera.
// The collision reader is two-sided; there is no near-plane blind zone.
template<class Ray> bool direct_clear(const Vector3& origin,const Vector3& target,Ray ray,float* first=nullptr){
    if(!projection_math::finite_position(origin)||!projection_math::finite_position(target))return false;
    const auto delta=target-origin;const float distance=Vector3::Magnitude(delta);
    if(!std::isfinite(distance)||distance<=.05f)return false;
    const auto direction=delta/distance;constexpr float guard=.02f;
    const float hit=ray(origin-direction*guard,direction,distance+guard);
    if(first)*first=hit;
    return std::isfinite(hit)&&hit>=distance+guard;
}
inline bool equal(const Vector3& a,const Vector3& b){return a.x==b.x&&a.y==b.y&&a.z==b.z;}
// Only identical, stationary rays may reuse a result for one display interval.
// New spawn IDs, worlds, geometry and any endpoint movement require a fresh ray.
struct cache {
    struct entry {key identity;Vector3 origin,target;long long at=0;bool blocked=true,used=false;};
    std::array<entry,16> entries{};size_t cursor=0;
    template<class Ray> bool blocked(key identity,const Vector3& origin,const Vector3& target,
                                   long long now,bool ready,Ray ray) {
        if(!ready||!identity.id||!projection_math::finite_position(origin)||!projection_math::finite_position(target)) {
            entries={};return true;
        }
        for(const auto& e:entries)if(e.used&&e.identity==identity&&now>=e.at&&now-e.at<16&&
            equal(e.origin,origin)&&equal(e.target,target))return e.blocked;
        const Vector3 delta=target-origin;const float distance=Vector3::Magnitude(delta);
        if(!std::isfinite(distance)||distance<=.05f)return true;
        const float hit=ray(origin,delta/distance,distance);
        const bool result=!std::isfinite(hit)||hit<distance-.05f;
        entries[cursor++%entries.size()]={identity,origin,target,now,result,true};return result;
    }
};
}
