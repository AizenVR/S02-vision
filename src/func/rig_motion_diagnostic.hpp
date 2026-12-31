#pragma once
#include "rig_snapshot.hpp"
#include "rig_visual_policy.hpp"
#include <cmath>
namespace rig_motion_diagnostic {
inline bool changed(const rig_snapshot::Pose& previous,const Vector3& prior_root,
                    const rig_snapshot::Pose& current,const Vector3& current_root) noexcept {
    if (!rig_visual_policy::finite(prior_root) || !rig_visual_policy::finite(current_root)) return false;
    constexpr int joints[]={10,9,8,11,12,13,14,15,16,19,20};
    for(int id:joints) if(previous.valid[id] && current.valid[id] &&
                          rig_visual_policy::finite(previous.points[id]) &&
                          rig_visual_policy::finite(current.points[id])) {
        const Vector3 old_rel=previous.points[id]-prior_root;
        const Vector3 new_rel=current.points[id]-current_root;
        if(rig_visual_policy::dist_squared(old_rel,new_rel)>.0016f) return true;
    }
    return false;
}
}
