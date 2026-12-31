#pragma once
// Shared feature core: Wolsaw's world-space yaw/pitch and S's time-normalized
// exponential steering. Unity +Y up, +Z forward; yaw/pitch in degrees.
// This does not identify or control a camera input in the target runtime.
#include <algorithm>
#include <cmath>
#include "aim_world_angles.hpp"

namespace aim_reference_core {
inline constexpr float kReferenceFrameMs = 1000.f / 60.f;

struct Solution {
    float goal_yaw = 0.f;
    float goal_pitch = 0.f;
    float yaw = 0.f;
    float pitch = 0.f;
    bool valid = false;
};

inline float gain(float smooth_divisor, float elapsed_ms) noexcept {
    if (!std::isfinite(smooth_divisor) || !std::isfinite(elapsed_ms) ||
        smooth_divisor < 1.f || smooth_divisor > 30.f ||
        elapsed_ms <= 0.f || elapsed_ms > 100.f) return NAN;
    if (smooth_divisor <= 1.f) return 1.f;
    // At 60 Hz this matches the old 1/smooth gain. At any other tick rate
    // it covers the same fraction after the same elapsed wall time.
    return 1.f - std::pow(1.f - 1.f / smooth_divisor,
                          elapsed_ms / kReferenceFrameMs);
}

inline Solution solve(float dx, float dy, float dz,
                      float view_yaw, float view_pitch,
                      float elapsed_ms, float smooth_divisor,
                      float max_step_per_reference_frame, float deadzone) noexcept {
    if (!std::isfinite(view_yaw) || !std::isfinite(view_pitch) ||
        std::fabs(view_pitch) > 89.5f || !std::isfinite(max_step_per_reference_frame) ||
        max_step_per_reference_frame <= 0.f || max_step_per_reference_frame > 90.f ||
        !std::isfinite(deadzone) || deadzone < 0.f || deadzone > 3.f) return {};
    const auto goal = aim_world_angles::direction(dx, dy, dz, view_yaw);
    if (!goal.valid) return {};
    const float alpha = gain(smooth_divisor, elapsed_ms);
    if (!std::isfinite(alpha)) return {};
    const float max_step = max_step_per_reference_frame *
                           (elapsed_ms / kReferenceFrameMs);
    const float yaw_delta = std::remainder(goal.yaw - view_yaw, 360.f);
    const float pitch_delta = goal.pitch - view_pitch;
    const float yaw_step = std::fabs(yaw_delta) <= deadzone ? 0.f :
        std::clamp(yaw_delta * alpha, -max_step, max_step);
    const float pitch_step = std::fabs(pitch_delta) <= deadzone ? 0.f :
        std::clamp(pitch_delta * alpha, -max_step, max_step);
    Solution result{};
    result.goal_yaw = goal.yaw;
    result.goal_pitch = goal.pitch;
    result.yaw = std::remainder(view_yaw + yaw_step, 360.f);
    result.pitch = std::clamp(view_pitch + pitch_step, -89.f, 89.f);
    result.valid = std::isfinite(result.yaw) && std::isfinite(result.pitch);
    return result;
}
} // namespace aim_reference_core
