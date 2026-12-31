#pragma once
#include "rig_snapshot.hpp"
#include <algorithm>
#include <cmath>

namespace rig_visual_policy {
inline constexpr long long kBoneBlendMs = 170;
inline constexpr float kMaxLiveRootDeltaMeters = 4.f;
inline constexpr float kMaxInterSampleRootDeltaMeters = 3.f;
inline constexpr float kMaxJointMotionMeters = 1.f;

inline bool finite(const Vector3& p) noexcept {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
           std::fabs(p.x)<100000.f && std::fabs(p.y)<100000.f && std::fabs(p.z)<100000.f;
}
inline float dist_squared(const Vector3& a, const Vector3& b) noexcept {
    const Vector3 d=a-b;
    return d.x*d.x+d.y*d.y+d.z*d.z;
}

// Reproject the last verified pose using the newest player root. Blend only
// relative limb positions after a new verified pose arrives; the camera and
// player translation are never smoothed. This is display-only geometry.
inline rig_snapshot::Pose display_pose(const rig_snapshot::Pose& current,
                                       const Vector3& sampled_root,
                                       const Vector3& live_root,
                                       const rig_snapshot::Pose* previous,
                                       const Vector3& previous_root,
                                       long long new_pose_arrival_ms,
                                       long long now) noexcept {
    rig_snapshot::Pose out{};
    if (!finite(sampled_root) || !finite(live_root) ||
        !std::isfinite(dist_squared(sampled_root,live_root)) ||
        dist_squared(sampled_root,live_root) >
            kMaxLiveRootDeltaMeters*kMaxLiveRootDeltaMeters) return out;
    out=current;
    const bool use_blend=previous && finite(previous_root) &&
        dist_squared(previous_root,sampled_root)<=
            kMaxInterSampleRootDeltaMeters*kMaxInterSampleRootDeltaMeters &&
        new_pose_arrival_ms>0 && now>=new_pose_arrival_ms &&
        now-new_pose_arrival_ms<kBoneBlendMs;
    const float t=use_blend ?
        std::clamp(float(now-new_pose_arrival_ms)/float(kBoneBlendMs),0.f,1.f) : 1.f;
    for(int i=0;i<rig_snapshot::kBoneCount;++i) {
        if(!current.valid[i] || !finite(current.points[i])) {
            out.valid[i]=false;
            continue;
        }
        Vector3 relative=current.points[i]-sampled_root;
        if(use_blend && previous->valid[i] && finite(previous->points[i])) {
            const Vector3 old_relative=previous->points[i]-previous_root;
            if(dist_squared(old_relative,relative)<=
                kMaxJointMotionMeters*kMaxJointMotionMeters)
                relative=old_relative*(1.f-t)+relative*t;
        }
        out.points[i]=live_root+relative;
        out.valid[i]=finite(out.points[i]);
    }
    return out;
}
}  // namespace rig_visual_policy
