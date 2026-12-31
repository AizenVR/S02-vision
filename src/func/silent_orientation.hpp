#pragma once
// Pure orientation geometry shared by the live SilentAim worker and host tests.
// Quaternion order follows the already-used combat::view_quat convention.
#include "silent_angles.hpp"
#include "../other/vector3.h"
#include <cmath>
#include <algorithm>

namespace silent_orientation {
struct Pair { Vector4 view; Vector4 yaw; };
static_assert(sizeof(Pair) == sizeof(float) * 8, "orientation pair must be 32 bytes");
inline bool valid_quaternion(const Vector4& q) noexcept {
    const float n = q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w;
    return std::isfinite(n) && n > .70f && n < 1.30f;
}
inline bool for_target(const silent_angles::Vec3& eye,
                       const silent_angles::Vec3& target,
                       const silent_angles::Vec3& forward,
                       Pair& out, silent_angles::Delta& delta) noexcept {
    delta = silent_angles::world_delta(eye, target, forward);
    if (!delta.valid) return false;
    const float horizontal = std::hypot(forward.x, forward.z);
    const float fnorm = std::hypot(horizontal, forward.y);
    if (!std::isfinite(fnorm) || fnorm < .001f) return false;
    const float yaw = std::atan2(forward.x, forward.z) * silent_angles::kRadToDeg + delta.yaw_deg;
    const float pitch = std::clamp(
        -std::asin(std::clamp(forward.y / fnorm, -1.f, 1.f)) * silent_angles::kRadToDeg + delta.pitch_deg,
        -89.f, 89.f);
    const float hy = yaw * (silent_angles::kPi / 360.f);
    const float hp = pitch * (silent_angles::kPi / 360.f);
    const float cy = std::cos(hy), sy = std::sin(hy), cp = std::cos(hp), sp = std::sin(hp);
    out.view = Vector4(cy*sp, sy*cp, -sy*sp, cy*cp);
    out.yaw = Vector4(0.f, sy, 0.f, cy);
    return valid_quaternion(out.view) && valid_quaternion(out.yaw);
}
}
