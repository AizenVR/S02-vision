#pragma once
// Solve the exact world-space sight line from the weapon's sampled ray origin
// to the selected ESP rig bone. The result is geometry only; it does not
// identify the game's camera pitch input or prove where a shot will go.
#include <cmath>
#include "aim_world_angles.hpp"
#include "../other/vector3.h"

namespace aim_bone_ray {
struct Solution {
    float yaw = 0.f;
    float pitch = 0.f;
    float distance = 0.f;
    bool valid = false;
};

inline Solution toward(const Vector3& ray_origin, const Vector3& bone,
                       float fallback_yaw) noexcept {
    const auto finite_position = [](const Vector3& p) noexcept {
        return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
               std::fabs(p.x) < 10000.f && std::fabs(p.y) < 10000.f &&
               std::fabs(p.z) < 10000.f;
    };
    if (!finite_position(ray_origin) || !finite_position(bone) ||
        !std::isfinite(fallback_yaw)) return {};
    const float dx = bone.x - ray_origin.x;
    const float dy = bone.y - ray_origin.y;
    const float dz = bone.z - ray_origin.z;
    const float distance = std::hypot(std::hypot(dx, dz), dy);
    const auto angles = aim_world_angles::direction(dx, dy, dz, fallback_yaw);
    if (!angles.valid || !std::isfinite(distance)) return {};
    return {angles.yaw, angles.pitch, distance, true};
}

// Angular error measured from a transform's observed world-space forward
// vector. Unlike a requested aim angle this can be used to validate a readback
// (still not proof that the gameplay camera or projectile uses the transform).
inline float measured_error_degrees(const Vector3& origin, const Vector3& bone,
                                    const Vector3& observed_forward) noexcept {
    const float dx = bone.x - origin.x;
    const float dy = bone.y - origin.y;
    const float dz = bone.z - origin.z;
    const float dist = std::hypot(std::hypot(dx, dz), dy);
    const float length = std::hypot(std::hypot(observed_forward.x, observed_forward.z),
                                     observed_forward.y);
    if (!std::isfinite(dist) || dist < .01f ||
        !std::isfinite(length) || length < .001f ||
        !std::isfinite(observed_forward.x) ||
        !std::isfinite(observed_forward.y) ||
        !std::isfinite(observed_forward.z)) return NAN;
    const float cosine = (dx*observed_forward.x + dy*observed_forward.y +
                          dz*observed_forward.z) / (dist * length);
    if (!std::isfinite(cosine)) return NAN;
    constexpr float kDeg = 57.2957795130823209f;
    return std::acos(std::fmax(-1.f, std::fmin(1.f, cosine))) * kDeg;
}

// Angular error between the returned forward direction and the bone. Useful
// for tests/telemetry; a zero error is NOT evidence of a working camera input.
inline float angular_error_degrees(const Vector3& origin, const Vector3& bone,
                                   const Solution& aim) noexcept {
    if (!aim.valid) return NAN;
    const float dx = bone.x - origin.x;
    const float dy = bone.y - origin.y;
    const float dz = bone.z - origin.z;
    const float distance = std::hypot(std::hypot(dx, dz), dy);
    if (!std::isfinite(distance) || distance < .01f) return NAN;
    constexpr float rad = .01745329251994329577f;
    constexpr float deg = 57.2957795130823209f;
    const float yaw = aim.yaw * rad;
    const float pitch = aim.pitch * rad;
    const float cp = std::cos(pitch);
    const float fx = std::sin(yaw) * cp;
    const float fy = -std::sin(pitch);
    const float fz = std::cos(yaw) * cp;
    const float dot = (fx*dx + fy*dy + fz*dz) / distance;
    return std::acos(std::fmax(-1.f, std::fmin(1.f, dot))) * deg;
}
} // namespace aim_bone_ray
