#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

// Geometry and target-priority rules ported from Wolsaw/src/func/visuals.cpp.
// All distances use Unity world units; angles use degrees, Y-up, +Z forward.
namespace wolsaw_aim {

constexpr float kRadToDeg = 57.29577951308232f;
constexpr float kHalfDegToRad = 0.008726646259971648f;

struct Vec3 { float x{}, y{}, z{}; };
struct Quaternion { float x{}, y{}, z{}, w{1.f}; };

struct Candidate {
    std::uint64_t object{};
    std::uint32_t id{};
    Vec3 position{};
    float angle = std::numeric_limits<float>::infinity();
    float distance = std::numeric_limits<float>::infinity();
    int health{};
    bool precise{};
};

struct TargetMode {
    // 0 = closest to crosshair, 1 = lowest HP, 2 = nearest distance.
    int priority{};
    float angular_radius = 30.f;
    float max_distance = 300.f;
};

inline bool finite(Vec3 v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
           std::fabs(v.x) < 10000.f && std::fabs(v.y) < 10000.f &&
           std::fabs(v.z) < 10000.f;
}

inline bool normalize(Vec3& v) noexcept {
    if (!finite(v)) return false;
    const float length = std::hypot(v.x, std::hypot(v.y, v.z));
    if (!std::isfinite(length) || length < 0.01f) return false;
    v.x /= length; v.y /= length; v.z /= length;
    return true;
}

inline bool angle_to(Vec3 eye, Vec3 forward, Vec3 target, float& degrees) noexcept {
    if (!finite(eye) || !finite(target) || !normalize(forward)) return false;
    Vec3 direction{target.x - eye.x, target.y - eye.y, target.z - eye.z};
    if (!normalize(direction)) return false;
    const float dot = std::clamp(forward.x * direction.x +
                                 forward.y * direction.y +
                                 forward.z * direction.z, -1.f, 1.f);
    degrees = std::acos(dot) * kRadToDeg;
    return std::isfinite(degrees);
}

inline bool valid(const Candidate& candidate, const TargetMode& mode) noexcept {
    return candidate.object != 0 && candidate.health > 0 && finite(candidate.position) &&
           std::isfinite(candidate.angle) && candidate.angle <= mode.angular_radius &&
           std::isfinite(candidate.distance) && candidate.distance >= 0.f &&
           candidate.distance <= mode.max_distance;
}

inline bool preferable(const Candidate& proposed, const Candidate& current,
                       const TargetMode& mode) noexcept {
    if (!valid(proposed, mode)) return false;
    if (!valid(current, mode)) return true;
    switch (mode.priority) {
        case 1: // HP primary, angle secondary.
            return proposed.health < current.health ||
                   (proposed.health == current.health && proposed.angle < current.angle);
        case 2: // Distance primary, angle secondary.
            return proposed.distance < current.distance ||
                   (proposed.distance == current.distance && proposed.angle < current.angle);
        default:
            return proposed.angle < current.angle;
    }
}

struct Solution {
    bool valid{};
    float current_yaw{}, current_pitch{};
    float requested_yaw{}, requested_pitch{};
    float yaw{}, pitch{};
    Quaternion view{}, horizontal{};
};

inline float wrap_yaw(float angle) noexcept {
    return std::remainder(angle, 360.f);
}

inline Solution solve(Vec3 eye, Vec3 forward, Vec3 target,
                      float smoothing) noexcept {
    Solution out{};
    if (!finite(eye) || !finite(target) || !normalize(forward) ||
        !std::isfinite(smoothing) || smoothing < 1.f || smoothing > 100.f) return out;
    Vec3 direction{target.x - eye.x, target.y - eye.y, target.z - eye.z};
    if (!normalize(direction)) return out;

    out.current_yaw = std::atan2(forward.x, forward.z) * kRadToDeg;
    out.current_pitch = -std::asin(std::clamp(forward.y, -1.f, 1.f)) * kRadToDeg;
    out.requested_yaw = std::atan2(direction.x, direction.z) * kRadToDeg;
    out.requested_pitch = -std::asin(std::clamp(direction.y, -1.f, 1.f)) * kRadToDeg;
    out.yaw = wrap_yaw(out.current_yaw + wrap_yaw(out.requested_yaw - out.current_yaw) / smoothing);
    out.pitch = std::clamp(out.current_pitch +
        (out.requested_pitch - out.current_pitch) / smoothing, -89.f, 89.f);

    const float cy = std::cos(out.yaw * kHalfDegToRad);
    const float sy = std::sin(out.yaw * kHalfDegToRad);
    const float cp = std::cos(out.pitch * kHalfDegToRad);
    const float sp = std::sin(out.pitch * kHalfDegToRad);
    out.view = {sp * cy, sy * cp, -sy * sp, cy * cp};
    out.horizontal = {0.f, sy, 0.f, cy};
    out.valid = std::isfinite(out.yaw) && std::isfinite(out.pitch) &&
                std::isfinite(out.view.x) && std::isfinite(out.view.y) &&
                std::isfinite(out.view.z) && std::isfinite(out.view.w);
    return out;
}

} // namespace wolsaw_aim
