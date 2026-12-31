#pragma once
// Deterministic, frame-time-aware critically damped aim response.
// Velocity persists only for a verified target/session; no random jitter.
#include "vibehack_aim_core.hpp"
#include <algorithm>
#include <cmath>

namespace vision_human_smooth {
struct Velocity {
    float pitch = 0.f;
    float yaw = 0.f;
    void reset() noexcept { *this = Velocity{}; }
};

inline float channel(float current, float target, float dt, float tau,
                     float& velocity, bool angular) noexcept {
    const float error = angular ? vibehack_aim::wrap(current - target)
                                : current - target;
    if (std::fabs(error) < .09f) {
        velocity = 0.f;
        return angular ? vibehack_aim::wrap(target) : target;
    }
    const float omega = 2.f / tau;
    const float exp_term = std::exp(-omega * dt);
    const float temporary = (velocity + omega * error) * dt;
    const float remaining = (error + temporary) * exp_term;
    float next = current - error + remaining;
    float next_velocity = (velocity - omega * temporary) * exp_term;

    // Per-frame angular velocity limit prevents large snap movements. The
    // critical-damping curve already decelerates as the target is approached.
    const float step = angular ? vibehack_aim::wrap(next - current) : next - current;
    const float max_step = 540.f * dt;
    if (std::fabs(step) > max_step) {
        next = current + std::copysign(max_step, step);
        next_velocity = std::copysign(std::min(std::fabs(next_velocity), 540.f), step);
    }
    // No overshoot: a moving target may change direction between frames.
    const float remaining_after = angular ? vibehack_aim::wrap(target - next) : target - next;
    if ((error > 0.f && remaining_after > 0.f) ||
        (error < 0.f && remaining_after < 0.f)) {
        next = target;
        next_velocity = 0.f;
    }
    velocity = std::clamp(next_velocity, -540.f, 540.f);
    return angular ? vibehack_aim::wrap(next) : next;
}

inline vibehack_aim::Solution solve(vibehack_aim::Vec3 eye,
                                   vibehack_aim::Angles current,
                                   vibehack_aim::Vec3 target,
                                   float seconds, float smooth_ms,
                                   Velocity& velocity) noexcept {
    vibehack_aim::Solution out{};
    vibehack_aim::Angles wanted{};
    if (!vibehack_aim::finite(eye) || !vibehack_aim::finite(target) ||
        !vibehack_aim::target_angles(eye, target, wanted) ||
        !std::isfinite(current.pitch) || !std::isfinite(current.yaw) ||
        std::fabs(current.pitch) > 89.5f ||
        !std::isfinite(seconds) || seconds <= 0.f || seconds > .1f ||
        !std::isfinite(smooth_ms) || smooth_ms < 0.f || smooth_ms > 200.f) {
        velocity.reset();
        return out;
    }
    out.current_pitch = current.pitch;
    out.current_yaw = current.yaw;
    if (smooth_ms < .5f) {
        velocity.reset();
        out.pitch = wanted.pitch;
        out.yaw = wanted.yaw;
    } else {
        const float dt = std::clamp(seconds, .008f, .06f);
        const float tau = std::clamp(.05f + smooth_ms * .001f, .05f, .25f);
        out.pitch = channel(current.pitch, wanted.pitch, dt, tau, velocity.pitch, false);
        out.yaw = channel(current.yaw, wanted.yaw, dt, tau, velocity.yaw, true);
    }
    out.pitch = std::clamp(out.pitch, -89.f, 89.f);
    out.yaw = vibehack_aim::wrap(out.yaw);
    out.pitch_delta = out.pitch - current.pitch;
    out.yaw_delta = vibehack_aim::wrap(out.yaw - current.yaw);
    out.view = vibehack_aim::view_quaternion(out.yaw, out.pitch);
    out.horizontal = vibehack_aim::yaw_quaternion(out.yaw);
    out.valid = std::isfinite(out.pitch) && std::isfinite(out.yaw) &&
        std::isfinite(out.view.w) && std::isfinite(out.horizontal.w);
    return out;
}
} // namespace vision_human_smooth
