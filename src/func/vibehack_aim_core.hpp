#pragma once

// External-only port of VibeHack's aim calculation and crosshair target order.
// Unity: right-handed world positions, Y up, +Z forward; angles in degrees.
// Inputs are validated snapshots. Runtime reads/writes belong to Vision adapters.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace vibehack_aim {
constexpr float kDegrees = 57.29577951308232f;
constexpr float kRadians = 0.017453292519943295f;
constexpr float kHalfRadians = kRadians * 0.5f;
constexpr std::int64_t kMinimumCommandIntervalMs = 32;

struct Vec3 { float x{}, y{}, z{}; };
struct Quaternion { float x{}, y{}, z{}, w{1.f}; };
struct Angles { float pitch{}, yaw{}; };

struct BoneChoice { int rig_id; const char* label; };
inline constexpr std::array<BoneChoice, 16> bone_choices{{
    {10, "Cabeca"}, {9, "Pescoco"}, {8, "Peito"}, {0, "Quadril"},
    {11, "Ombro esquerdo"}, {12, "Ombro direito"},
    {13, "Braco esquerdo"}, {14, "Braco direito"},
    {15, "Cotovelo esquerdo"}, {16, "Cotovelo direito"},
    {17, "Mao esquerda"}, {18, "Mao direita"},
    {3, "Joelho esquerdo"}, {4, "Joelho direito"},
    {5, "Pe esquerdo"}, {6, "Pe direito"}
}};
inline int bone_id(int index) noexcept {
    return index >= 0 && index < static_cast<int>(bone_choices.size())
        ? bone_choices[static_cast<std::size_t>(index)].rig_id : -1;
}

inline bool finite(Vec3 v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
           std::fabs(v.x) < 10000.f && std::fabs(v.y) < 10000.f && std::fabs(v.z) < 10000.f;
}
inline bool normalize(Vec3& v) noexcept {
    if (!finite(v)) return false;
    const float length = std::hypot(v.x, std::hypot(v.y, v.z));
    if (!std::isfinite(length) || length < 0.001f) return false;
    v.x /= length; v.y /= length; v.z /= length;
    return true;
}
inline float wrap(float degrees) noexcept {
    return std::remainder(degrees, 360.f);
}
inline bool orientation(Vec3 forward, Angles& out) noexcept {
    if (!normalize(forward)) return false;
    const float flat = std::hypot(forward.x, forward.z);
    if (flat < .001f) return false;
    out.pitch = -std::atan2(forward.y, flat) * kDegrees;
    out.yaw = std::atan2(forward.x, forward.z) * kDegrees;
    return std::isfinite(out.pitch) && std::isfinite(out.yaw);
}
// VibeHack aimbot.hpp: pitch = -asin(dy / length), yaw = atan2(dx, dz).
// atan2(dy, horizontal_length) is equivalent but stable near the poles.
inline bool target_angles(Vec3 eye, Vec3 target, Angles& out) noexcept {
    if (!finite(eye) || !finite(target)) return false;
    Vec3 delta{target.x - eye.x, target.y - eye.y, target.z - eye.z};
    if (!normalize(delta)) return false;
    const float flat = std::hypot(delta.x, delta.z);
    if (flat < .001f) return false;
    out.pitch = -std::atan2(delta.y, flat) * kDegrees;
    out.yaw = std::atan2(delta.x, delta.z) * kDegrees;
    return std::isfinite(out.pitch) && std::isfinite(out.yaw);
}

// The existing Vision FOV slider represents an angular radius. The projected
// radius must be the same as the FOV circle rendered by Vision.
inline float fov_radius_pixels(float radius_deg, float screen_height,
                               float projection_y_scale) noexcept {
    if (!std::isfinite(radius_deg) || !std::isfinite(screen_height) ||
        !std::isfinite(projection_y_scale) || screen_height <= 0.f ||
        projection_y_scale <= .01f || radius_deg < 1.f || radius_deg > 85.f)
        return 0.f;
    const float pixels = std::tan(radius_deg * kRadians) *
                         (screen_height * .5f) * projection_y_scale;
    return std::isfinite(pixels) ? std::clamp(pixels, 4.f, 4.f * screen_height) : 0.f;
}
inline bool screen_error(float x, float y, float width, float height,
                         float& out) noexcept {
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(width) ||
        !std::isfinite(height) || width <= 0.f || height <= 0.f) return false;
    out = std::hypot(x - width * .5f, y - height * .5f);
    return std::isfinite(out);
}

struct Candidate {
    std::uint64_t object{};
    std::uint32_t id{};
    Vec3 position{};
    float screen_error_px = std::numeric_limits<float>::infinity();
    float distance = std::numeric_limits<float>::infinity();
    int health{};
    bool precise{};
};
struct TargetMode {
    int priority = 0; // 0 crosshair (VibeHack), 1 HP, 2 distance
    float screen_radius_px = 0.f;
    float max_distance = 300.f;
};
inline bool valid(const Candidate& c, const TargetMode& mode) noexcept {
    return c.object && c.id && c.health > 0 && finite(c.position) &&
           std::isfinite(c.screen_error_px) && c.screen_error_px >= 0.f &&
           mode.screen_radius_px > 0.f && c.screen_error_px <= mode.screen_radius_px &&
           std::isfinite(c.distance) && c.distance >= 0.f &&
           c.distance <= mode.max_distance;
}
inline bool preferable(const Candidate& c, const Candidate& current,
                       const TargetMode& mode) noexcept {
    if (!valid(c, mode)) return false;
    if (!valid(current, mode)) return true;
    if (mode.priority == 1 && c.health != current.health)
        return c.health < current.health;
    if (mode.priority == 2 && c.distance != current.distance)
        return c.distance < current.distance;
    return c.screen_error_px < current.screen_error_px;
}

inline Quaternion view_quaternion(float yaw, float pitch) noexcept {
    const float cy = std::cos(yaw * kHalfRadians);
    const float sy = std::sin(yaw * kHalfRadians);
    const float cp = std::cos(pitch * kHalfRadians);
    const float sp = std::sin(pitch * kHalfRadians);
    return {sp * cy, sy * cp, -sy * sp, cy * cp};
}
inline Quaternion yaw_quaternion(float yaw) noexcept {
    return {0.f, std::sin(yaw * kHalfRadians), 0.f, std::cos(yaw * kHalfRadians)};
}
struct Solution {
    bool valid{};
    float current_yaw{}, current_pitch{};
    float yaw_delta{}, pitch_delta{};
    float yaw{}, pitch{};
    Quaternion view{}, horizontal{};
};
// VibeHack interpolation: lerp current pitch and shortest-path yaw to target.
// A time-normalized interpolation factor preserves the existing Vision ms UI.
inline Solution solve(Vec3 eye, Vec3 forward, Vec3 target, float dt_seconds,
                      float smooth_ms) noexcept {
    Solution out{};
    if (!std::isfinite(dt_seconds) || dt_seconds <= 0.f || dt_seconds > .1f ||
        !std::isfinite(smooth_ms) || smooth_ms < 0.f || smooth_ms > 500.f)
        return out;
    Angles current{}, requested{};
    if (!orientation(forward, current) || !target_angles(eye, target, requested))
        return out;
    const float factor = smooth_ms < .5f ? 1.f :
        std::clamp(1.f - std::exp(-dt_seconds * 1000.f / smooth_ms), .01f, .99f);
    out.current_yaw = current.yaw;
    out.current_pitch = current.pitch;
    out.pitch = std::clamp(current.pitch + (requested.pitch - current.pitch) * factor,
                           -89.f, 89.f);
    out.yaw = wrap(current.yaw + wrap(requested.yaw - current.yaw) * factor);
    out.yaw_delta = wrap(out.yaw - current.yaw);
    out.pitch_delta = out.pitch - current.pitch;
    out.view = view_quaternion(out.yaw, out.pitch);
    out.horizontal = yaw_quaternion(out.yaw);
    out.valid = std::isfinite(out.yaw) && std::isfinite(out.pitch) &&
                std::isfinite(out.view.w) && std::isfinite(out.horizontal.w);
    return out;
}

struct FrameState {
    std::uint64_t last_camera{}, last_sample{};
    std::int64_t last_command_ms{}, last_attempt_ms{};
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
} // namespace vibehack_aim
