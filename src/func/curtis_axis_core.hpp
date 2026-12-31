#pragma once
// Curtis pitch/yaw rig channels: local X on the camera pivot, local Y on the
// parent body. This core has no target addresses or process dependencies.
#include <algorithm>
#include <cmath>

namespace vision_curtis_axes {
struct Quaternion { float x{}, y{}, z{}, w{1.f}; };
struct Pair { Quaternion pitch{}, yaw{}; bool valid{}; };
inline constexpr float kHalfRadians = 0.008726646259971648f;
inline bool finite(const Quaternion& q) noexcept {
    return std::isfinite(q.x) && std::isfinite(q.y) &&
           std::isfinite(q.z) && std::isfinite(q.w);
}
inline bool norm_ok(const Quaternion& q) noexcept {
    if (!finite(q)) return false;
    const float norm = q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w;
    return norm > .94f && norm < 1.06f;
}
inline bool pitch_shape(const Quaternion& q) noexcept {
    return norm_ok(q) && std::fabs(q.y) < .06f && std::fabs(q.z) < .06f;
}
inline bool yaw_shape(const Quaternion& q) noexcept {
    return norm_ok(q) && std::fabs(q.x) < .06f && std::fabs(q.z) < .06f;
}
inline float wrap(float degrees) noexcept {
    if (!std::isfinite(degrees)) return degrees;
    degrees = std::fmod(degrees + 180.f, 360.f);
    if (degrees < 0.f) degrees += 360.f;
    return degrees - 180.f;
}
inline float yaw_degrees(const Quaternion& q) noexcept {
    return 2.f * std::atan2(q.y, q.w) * 57.29577951308232f;
}
inline Pair plan(float pitch_degrees, float yaw_degrees_target,
                 Quaternion observed_pitch, Quaternion observed_yaw,
                 float expected_current_yaw, float yaw_tolerance = 12.f) noexcept {
    Pair result{};
    if (!std::isfinite(pitch_degrees) || !std::isfinite(yaw_degrees_target) ||
        !std::isfinite(expected_current_yaw) || !std::isfinite(yaw_tolerance) ||
        std::fabs(pitch_degrees) > 89.f || yaw_tolerance < 0.f ||
        yaw_tolerance > 30.f || !pitch_shape(observed_pitch) ||
        !yaw_shape(observed_yaw) ||
        std::fabs(wrap(yaw_degrees(observed_yaw) - expected_current_yaw)) >
            yaw_tolerance) return result;
    const float ps = observed_pitch.w < 0.f ? -1.f : 1.f;
    const float ys = observed_yaw.w < 0.f ? -1.f : 1.f;
    const float p = pitch_degrees * kHalfRadians;
    const float y = wrap(yaw_degrees_target) * kHalfRadians;
    result.pitch = {ps * std::sin(p), 0.f, 0.f, ps * std::cos(p)};
    result.yaw = {0.f, ys * std::sin(y), 0.f, ys * std::cos(y)};
    result.valid = pitch_shape(result.pitch) && yaw_shape(result.yaw);
    return result;
}
} // namespace vision_curtis_axes
