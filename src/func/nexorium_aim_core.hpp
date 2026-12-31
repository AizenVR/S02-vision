#pragma once

// Nexorium-style external camera aim core.
// Unity Y-up, +Z forward, degrees, world units, elapsed seconds.
// No target addresses, memory operations or Android dependencies.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace nexorium_aim {
constexpr float kDegrees = 57.29577951308232f;
constexpr float kHalfRadians = 0.008726646259971648f;
constexpr float kSnapCapDegrees = 18.f;
constexpr float kMaximumDegreesPerSecond = 180.f;
constexpr std::int64_t kMinimumCommandIntervalMs = 32;

struct Vec3 { float x{}, y{}, z{}; };
struct Quaternion { float x{}, y{}, z{}, w{1.f}; };
struct Angles { float pitch{}, yaw{}; };

inline bool finite(Vec3 v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
           std::fabs(v.x) < 10000.f && std::fabs(v.y) < 10000.f && std::fabs(v.z) < 10000.f;
}
inline bool normalize(Vec3& value) noexcept {
    if (!finite(value)) return false;
    const float length = std::hypot(value.x, std::hypot(value.y, value.z));
    if (!std::isfinite(length) || length < 0.01f) return false;
    value.x /= length; value.y /= length; value.z /= length;
    return true;
}
inline float wrap(float degrees) noexcept { return std::remainder(degrees, 360.f); }
inline bool orientation(Vec3 forward, Angles& out) noexcept {
    if (!normalize(forward)) return false;
    const float flat = std::hypot(forward.x, forward.z);
    if (flat < 0.001f) return false;
    out = {-std::atan2(forward.y, flat) * kDegrees,
           std::atan2(forward.x, forward.z) * kDegrees};
    return std::isfinite(out.pitch) && std::isfinite(out.yaw);
}
// Port of Nexorium aim_math::angles_to. Angles represent relative
// camera corrections, not absolute rotations or server-authoritative shots.
inline bool angles_to(Vec3 target, Vec3 origin, Vec3 forward,
                      Angles& correction) noexcept {
    correction = {};
    if (!finite(target) || !finite(origin) || !normalize(forward)) return false;
    Vec3 delta{target.x - origin.x, target.y - origin.y, target.z - origin.z};
    if (!finite(delta)) return false;
    const float flat = std::hypot(delta.x, delta.z);
    const float forward_flat = std::hypot(forward.x, forward.z);
    if (flat < 0.001f || forward_flat < 0.001f) return false;
    correction.yaw = wrap((std::atan2(delta.x, delta.z) -
                           std::atan2(forward.x, forward.z)) * kDegrees);
    correction.pitch = (std::atan2(forward.y, forward_flat) -
                        std::atan2(delta.y, flat)) * kDegrees;
    return std::isfinite(correction.pitch) && std::isfinite(correction.yaw);
}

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
    int priority = 0;  // 0: crosshair, 1: HP, 2: distance
    float angular_radius = 30.f;
    float max_distance = 300.f;
};
inline bool angle_to(Vec3 eye, Vec3 forward, Vec3 target, float& result) noexcept {
    Angles correction{};
    if (!angles_to(target, eye, forward, correction)) return false;
    result = std::hypot(correction.pitch, correction.yaw);
    return std::isfinite(result);
}
inline bool valid(const Candidate& item, const TargetMode& mode) noexcept {
    return item.object && item.id && item.health > 0 && finite(item.position) &&
           std::isfinite(item.angle) && item.angle >= 0.f &&
           item.angle <= mode.angular_radius && std::isfinite(item.distance) &&
           item.distance >= 0.f && item.distance <= mode.max_distance;
}
inline bool preferable(const Candidate& candidate, const Candidate& incumbent,
                       const TargetMode& mode) noexcept {
    if (!valid(candidate, mode)) return false;
    if (!valid(incumbent, mode)) return true;
    if (mode.priority == 1 && candidate.health != incumbent.health)
        return candidate.health < incumbent.health;
    if (mode.priority == 2 && candidate.distance != incumbent.distance)
        return candidate.distance < incumbent.distance;
    return candidate.angle < incumbent.angle;
}
inline Quaternion view_quaternion(float yaw, float pitch) noexcept {
    const float cy = std::cos(yaw * kHalfRadians);
    const float sy = std::sin(yaw * kHalfRadians);
    const float cp = std::cos(pitch * kHalfRadians);
    const float sp = std::sin(pitch * kHalfRadians);
    return {sp * cy, sy * cp, -sy * sp, cy * cp};
}
inline Quaternion yaw_quaternion(float yaw) noexcept {
    return {0.f, std::sin(yaw * kHalfRadians), 0.f,
            std::cos(yaw * kHalfRadians)};
}
struct Solution {
    bool valid{};
    float current_yaw{}, current_pitch{};
    float yaw_delta{}, pitch_delta{};
    float yaw{}, pitch{};
    Quaternion view{}, horizontal{};
};
// Port of Nexorium aim_math::correction: snap when smoothing < 0.5 ms,
// otherwise exponential time-normalized movement capped per frame.
inline Solution solve(Vec3 eye, Vec3 forward, Vec3 target, float dt_seconds,
                      float smooth_ms) noexcept {
    Solution result{};
    if (!std::isfinite(dt_seconds) || dt_seconds <= 0.f || dt_seconds > .1f ||
        !std::isfinite(smooth_ms) || smooth_ms < 0.f || smooth_ms > 500.f)
        return result;
    Angles current{}, requested{};
    if (!orientation(forward, current) ||
        !angles_to(target, eye, forward, requested)) return result;
    float pitch = requested.pitch;
    float yaw = requested.yaw;
    if (smooth_ms < .5f) {
        pitch = std::clamp(pitch, -kSnapCapDegrees, kSnapCapDegrees);
        yaw = std::clamp(yaw, -kSnapCapDegrees, kSnapCapDegrees);
    } else {
        const float gain = 1.f - std::exp(-dt_seconds * 1000.f / smooth_ms);
        const float max_step = kMaximumDegreesPerSecond * dt_seconds;
        pitch = std::clamp(pitch * gain, -max_step, max_step);
        yaw = std::clamp(yaw * gain, -max_step, max_step);
    }
    result.current_pitch = current.pitch;
    result.current_yaw = current.yaw;
    result.pitch = std::clamp(current.pitch + pitch, -89.f, 89.f);
    result.yaw = wrap(current.yaw + yaw);
    result.pitch_delta = result.pitch - current.pitch;
    result.yaw_delta = wrap(result.yaw - current.yaw);
    result.view = view_quaternion(result.yaw, result.pitch);
    result.horizontal = yaw_quaternion(result.yaw);
    result.valid = std::isfinite(result.pitch) && std::isfinite(result.yaw) &&
                   std::isfinite(result.view.w) && std::isfinite(result.horizontal.w);
    return result;
}
struct FrameState {
    std::uint64_t last_camera{}, last_sample{};
    std::int64_t last_command_ms{};
    std::int64_t last_attempt_ms{};
};
inline bool can_command(const FrameState& state, std::int64_t now_ms,
                        std::uint64_t camera, std::uint64_t sample,
                        std::int64_t age_ms, int source) noexcept {
    return source == 1 && camera && sample && now_ms > 0 &&
           age_ms >= 0 && age_ms <= 150 &&
           (!state.last_attempt_ms ||
            (now_ms >= state.last_attempt_ms &&
             now_ms - state.last_attempt_ms >= kMinimumCommandIntervalMs)) &&
           !(state.last_camera == camera && state.last_sample == sample);
}
inline float elapsed_seconds(const FrameState& state, std::int64_t now_ms) noexcept {
    if (!state.last_command_ms || now_ms <= state.last_command_ms) return 1.f / 60.f;
    return std::clamp((now_ms - state.last_command_ms) * .001f, .008f, .1f);
}
} // namespace nexorium_aim
