#pragma once

// Lightweight 3D pose for the on-screen overlay. The model's actual
// root rotation is used for facing when available, with displacement as a
// fallback. These points remain estimated, NOT per-bone animator transforms.
#include "../other/vector3.h"
#include <cstdint>
#include <algorithm>
#include <cmath>

namespace skeleton_pose {

struct Motion {
    uint32_t object_id = 0;
    Vector3 previous{0.f, 0.f, 0.f};
    Vector3 facing{0.f, 0.f, 1.f};
    float phase = 0.f;
    float activity = 0.f;
    long long updated_ms = 0;
    long long heading_probe_ms = 0;
    long long model_heading_ms = 0;
    bool initialized = false;
};

enum Joint {
    Head, Neck, Chest, Spine, Hips,
    LShoulder, LUpperArm, LForearm, LHand,
    RShoulder, RUpperArm, RForearm, RHand,
    LUpperLeg, LKnee, LFoot, LToe,
    RUpperLeg, RKnee, RFoot, RToe,
    JointCount
};

struct Link { Joint a, b; };
inline constexpr Link Links[] = {
    {Head, Neck}, {Neck, Chest}, {Chest, Spine}, {Spine, Hips},
    {Chest, LShoulder}, {LShoulder, LUpperArm}, {LUpperArm, LForearm}, {LForearm, LHand},
    {Chest, RShoulder}, {RShoulder, RUpperArm}, {RUpperArm, RForearm}, {RForearm, RHand},
    {Hips, LUpperLeg}, {LUpperLeg, LKnee}, {LKnee, LFoot}, {LFoot, LToe},
    {Hips, RUpperLeg}, {RUpperLeg, RKnee}, {RKnee, RFoot}, {RFoot, RToe}
};

inline bool valid(const Vector3& p) noexcept {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
           std::fabs(p.x) < 10000.f && std::fabs(p.y) < 10000.f && std::fabs(p.z) < 10000.f;
}

// Read-only facing direction from the real model transform, refreshed at
// most five times per second to keep memory reads low.
inline void set_model_facing(Motion& m, const Vector3& facing, long long now) noexcept {
    const float len = std::hypot(facing.x, facing.z);
    if (!std::isfinite(len) || len < .2f || len > 2.f) return;
    const Vector3 next(facing.x / len, 0.f, facing.z / len);
    const float dot = m.facing.x * next.x + m.facing.z * next.z;
    const float blend = (m.model_heading_ms == 0 || dot < -.7f) ? 1.f : .42f;
    const float fx = (1.f - blend) * m.facing.x + blend * next.x;
    const float fz = (1.f - blend) * m.facing.z + blend * next.z;
    const float flen = std::hypot(fx, fz);
    if (flen > .01f) m.facing = Vector3(fx / flen, 0.f, fz / flen);
    m.model_heading_ms = now;
}

// The phase advances only with measured travel. Standing players don't
// magically keep walking, and teleports/respawns never produce giant limbs.
inline void advance(Motion& m, const Vector3& position, long long now) noexcept {
    if (!valid(position)) return;
    if (!m.initialized || now <= m.updated_ms || now - m.updated_ms > 500) {
        m.previous = position;
        m.updated_ms = now;
        m.activity = 0.f;
        m.initialized = true;
        return;
    }
    const float dt = std::clamp((now - m.updated_ms) * 0.001f, 0.001f, 0.5f);
    const float dx = position.x - m.previous.x;
    const float dz = position.z - m.previous.z;
    const float moved = std::hypot(dx, dz);
    if (moved > 2.5f) { // teleport, respawn, or a stale coordinate
        m.activity = 0.f;
        m.previous = position;
        m.updated_ms = now;
        return;
    }
    const float speed = moved / dt;
    const float intensity = std::clamp((speed - 0.12f) / 4.0f, 0.f, 1.f);
    const float smooth = std::clamp(dt * 9.0f, 0.f, 1.f);
    m.activity += (intensity - m.activity) * smooth;
    if (moved > .008f) {
        // Displacement-based yaw is a fallback: this build has no verified
        // animator-facing direction. Keep the last direction when stationary.
        if (now - m.model_heading_ms > 650) {
            const Vector3 travel(dx / moved, 0.f, dz / moved);
            const float alpha = std::clamp(dt * 8.f, 0.f, 1.f);
            const float fx = m.facing.x + (travel.x - m.facing.x) * alpha;
            const float fz = m.facing.z + (travel.z - m.facing.z) * alpha;
            const float len = std::hypot(fx, fz);
            if (len > .01f) m.facing = Vector3(fx / len, 0.f, fz / len);
        }
        m.phase = std::fmod(m.phase + moved * 7.5f, 6.283185307f);
    }
    m.previous = position;
    m.updated_ms = now;
}

// Modelled in metres around the live, projected player root. Shoulder/leg
// chains share a real 3D perspective and respond to movement, instead of the
// previous fixed 2D stick-figure template stretched from head to feet.
inline void joints(const Motion& m, const Vector3& origin, Vector3 out[JointCount]) noexcept {
    const float s = std::sin(m.phase) * m.activity;
    const float step_l = s;
    const float step_r = -s;
    const float lift_l = std::max(0.f, step_l) * .11f;
    const float lift_r = std::max(0.f, step_r) * .11f;
    const float bob = std::fabs(std::sin(m.phase * 2.f)) * .022f * m.activity;
    const Vector3 forward = m.facing;
    const Vector3 right(forward.z, 0.f, -forward.x);
    auto at = [&](float x, float y, float z) noexcept -> Vector3 {
        return Vector3(origin.x + right.x*x + forward.x*z,
                       origin.y + y + bob,
                       origin.z + right.z*x + forward.z*z);
    };
    out[Head] = at(0.f, 1.66f, .012f);
    out[Neck] = at(0.f, 1.45f, 0.f);
    out[Chest] = at(0.f, 1.23f, 0.f);
    out[Spine] = at(0.f, 1.04f, 0.f);
    out[Hips] = at(0.f, .84f, 0.f);
    out[LShoulder] = at(-.18f, 1.42f, 0.f);
    out[LUpperArm] = at(-.28f, 1.35f, -.035f * step_l);
    out[LForearm] = at(-.38f, 1.11f, -.17f * step_l);
    out[LHand] = at(-.41f, .93f, -.24f * step_l);
    out[RShoulder] = at(.18f, 1.42f, 0.f);
    out[RUpperArm] = at(.28f, 1.35f, -.035f * step_r);
    out[RForearm] = at(.38f, 1.11f, -.17f * step_r);
    out[RHand] = at(.41f, .93f, -.24f * step_r);
    out[LUpperLeg] = at(-.13f, .79f, 0.f);
    out[LKnee] = at(-.14f, .44f + lift_l*.4f, .15f * step_l);
    out[LFoot] = at(-.14f, .08f + lift_l, .30f * step_l);
    out[LToe] = at(-.14f, .045f + lift_l, .30f * step_l + .12f);
    out[RUpperLeg] = at(.13f, .79f, 0.f);
    out[RKnee] = at(.14f, .44f + lift_r*.4f, .15f * step_r);
    out[RFoot] = at(.14f, .08f + lift_r, .30f * step_r);
    out[RToe] = at(.14f, .045f + lift_r, .30f * step_r + .12f);
}

} // namespace skeleton_pose
