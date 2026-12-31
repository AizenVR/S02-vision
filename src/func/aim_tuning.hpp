#pragma once
#include <algorithm>
#include <cmath>

namespace aim_tuning {
inline float finite_clamp(float v, float low, float high, float fallback) noexcept {
    return std::isfinite(v) ? std::clamp(v, low, high) : fallback;
}
inline float next_angle(float current, float target, float smooth,
                        float max_step, float deadzone) noexcept {
    if (!std::isfinite(current) || !std::isfinite(target)) return current;
    const float delta = std::remainder(target - current, 360.f);
    if (std::fabs(delta) <= finite_clamp(deadzone, 0.f, 3.f, 0.f)) return current;
    const float divisor = finite_clamp(smooth, 1.f, 30.f, 5.f);
    const float cap = finite_clamp(max_step, 1.f, 90.f, 90.f);
    const float step = std::clamp(delta / divisor, -cap, cap);
    return std::remainder(current + step, 360.f);
}
// Unlike yaw, pitch is a bounded, non-circular angle. Never wrap it at 360.
// Keep the original yaw path identical to avoid regressions in horizontal aim.
inline float next_pitch(float current, float target, float smooth,
                        float max_step, float deadzone) noexcept {
    if (!std::isfinite(current) || !std::isfinite(target)) return current;
    const float from = std::clamp(current, -89.f, 89.f);
    const float to = std::clamp(target, -89.f, 89.f);
    const float delta = to - from;
    if (std::fabs(delta) <= finite_clamp(deadzone, 0.f, 3.f, 0.f)) return from;
    const float divisor = finite_clamp(smooth, 1.f, 30.f, 5.f);
    const float cap = finite_clamp(max_step, 1.f, 90.f, 90.f);
    return std::clamp(from + std::clamp(delta / divisor, -cap, cap), -89.f, 89.f);
}
struct SmoothedAngles { float yaw; float pitch; };
inline SmoothedAngles next_yaw_pitch(float current_yaw, float target_yaw,
                                    float current_pitch, float target_pitch,
                                    float smooth_yaw, float smooth_pitch,
                                    float max_step, float deadzone) noexcept {
    return {
        next_angle(current_yaw, target_yaw, smooth_yaw, max_step, deadzone),
        next_pitch(current_pitch, target_pitch, smooth_pitch, max_step, deadzone)
    };
}
}
