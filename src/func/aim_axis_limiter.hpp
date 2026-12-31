#pragma once
#include "wolsaw_aim_core.hpp"
#include <algorithm>
#include <cmath>

namespace aim_axis_limiter {
struct Step {
    float yaw = 0.f;
    float pitch = 0.f;
    float fraction = 0.f;
    bool valid = false;
};

inline Step calculate(const wolsaw_aim::Solution& solution,
                      float max_step_degrees, float deadzone_degrees) noexcept {
    if (!solution.valid || !std::isfinite(max_step_degrees) ||
        !std::isfinite(deadzone_degrees) || max_step_degrees <= 0.f ||
        deadzone_degrees < 0.f) return {};
    const float yaw_error = std::remainder(
        solution.requested_yaw - solution.current_yaw, 360.f);
    const float pitch_error = solution.requested_pitch - solution.current_pitch;
    const float error = std::hypot(yaw_error, pitch_error);
    if (!std::isfinite(error) || error <= deadzone_degrees || error < .001f) return {};
    float yaw_step = std::remainder(solution.yaw - solution.current_yaw, 360.f);
    float pitch_step = solution.pitch - solution.current_pitch;
    const float length = std::hypot(yaw_step, pitch_step);
    if (!std::isfinite(length) || length < .001f) return {};
    const float scale = std::min(1.f, max_step_degrees / length);
    yaw_step *= scale;
    pitch_step *= scale;
    return {wolsaw_aim::wrap_yaw(solution.current_yaw + yaw_step),
            std::clamp(solution.current_pitch + pitch_step, -89.f, 89.f),
            std::min(1.f, std::hypot(yaw_step, pitch_step) / error), true};
}

inline bool apply(wolsaw_aim::Solution& solution, const Step& step) noexcept {
    if (!solution.valid || !step.valid || !std::isfinite(step.yaw) ||
        !std::isfinite(step.pitch)) return false;
    solution.yaw = step.yaw;
    solution.pitch = step.pitch;
    const float cy = std::cos(step.yaw * wolsaw_aim::kHalfDegToRad);
    const float sy = std::sin(step.yaw * wolsaw_aim::kHalfDegToRad);
    const float cp = std::cos(step.pitch * wolsaw_aim::kHalfDegToRad);
    const float sp = std::sin(step.pitch * wolsaw_aim::kHalfDegToRad);
    solution.view = {sp * cy, sy * cp, -sy * sp, cy * cp};
    solution.horizontal = {0.f, sy, 0.f, cy};
    return std::isfinite(solution.view.x) && std::isfinite(solution.view.y) &&
           std::isfinite(solution.view.z) && std::isfinite(solution.view.w);
}
} // namespace aim_axis_limiter
