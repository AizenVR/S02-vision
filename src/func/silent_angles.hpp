#pragma once
// Screen-space angular deltas adapted from the Nexura projection geometry.
// Positive yaw = target to the right. Positive pitch = target above centre.
// Pure math: no writes, no target changes, no remote access.
#include <algorithm>
#include <cmath>

namespace silent_angles {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kRadToDeg = 180.f / kPi;
struct Vec3 { float x{}, y{}, z{}; };
struct Delta {
    float yaw_deg = 0.f;
    float pitch_deg = 0.f;
    bool valid = false;
};
inline float normalize_yaw(float angle_deg) noexcept {
    if (!std::isfinite(angle_deg)) return 0.f;
    float a = std::remainder(angle_deg, 360.f);
    if (a == -180.f) a = 180.f;
    return a;
}

// Nexura-style 3D delta derived from a live camera pose, not from pixels.
// In this game's camera convention positive pitch points downward.
// No memory writes: the direction calculation is independently testable.
inline Delta world_delta(const Vec3& eye, const Vec3& target,
                         const Vec3& camera_forward) noexcept {
    Delta out{};
    for (float v : {eye.x, eye.y, eye.z, target.x, target.y, target.z,
                    camera_forward.x, camera_forward.y, camera_forward.z})
        if (!std::isfinite(v)) return out;
    const float dx = target.x - eye.x;
    const float dy = target.y - eye.y;
    const float dz = target.z - eye.z;
    const float horizontal = std::hypot(dx, dz);
    const float length = std::hypot(horizontal, dy);
    const float forward_length = std::hypot(camera_forward.x,
            std::hypot(camera_forward.y, camera_forward.z));
    if (length < .001f || forward_length < .001f ||
        !std::isfinite(length) || !std::isfinite(forward_length)) return out;
    const float f_x = camera_forward.x / forward_length;
    const float f_y = camera_forward.y / forward_length;
    const float f_z = camera_forward.z / forward_length;
    if (horizontal < .0001f && std::hypot(f_x, f_z) < .0001f) return out;
    const float wanted_yaw = std::atan2(dx, dz) * kRadToDeg;
    const float current_yaw = std::atan2(f_x, f_z) * kRadToDeg;
    const float wanted_pitch = -std::atan2(dy, horizontal) * kRadToDeg;
    const float current_pitch = -std::asin(std::clamp(f_y, -1.f, 1.f)) * kRadToDeg;
    out.yaw_deg = normalize_yaw(wanted_yaw - current_yaw);
    out.pitch_deg = wanted_pitch - current_pitch;
    out.valid = std::isfinite(out.yaw_deg) && std::isfinite(out.pitch_deg);
    return out;
}

inline Delta screen_delta(float screen_x, float screen_y,
                          float center_x, float center_y,
                          float vertical_fov_deg, float screen_height) noexcept {
    Delta out{};
    if (!std::isfinite(screen_x) || !std::isfinite(screen_y) ||
        !std::isfinite(center_x) || !std::isfinite(center_y) ||
        !std::isfinite(vertical_fov_deg) || !std::isfinite(screen_height) ||
        screen_height <= 0.f || vertical_fov_deg <= 1.f || vertical_fov_deg >= 179.f)
        return out;
    const float tan_half = std::tan(vertical_fov_deg * (kPi / 360.f));
    if (!std::isfinite(tan_half) || tan_half <= 0.f) return out;
    const float focal_pixels = (screen_height * .5f) / tan_half;
    if (!std::isfinite(focal_pixels) || focal_pixels < 1.f) return out;
    out.yaw_deg = std::atan2(screen_x - center_x, focal_pixels) * kRadToDeg;
    out.pitch_deg = -std::atan2(screen_y - center_y, focal_pixels) * kRadToDeg;
    out.valid = std::isfinite(out.yaw_deg) && std::isfinite(out.pitch_deg);
    return out;
}
} // namespace silent_angles
