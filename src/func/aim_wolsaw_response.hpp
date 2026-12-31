#pragma once
// Observational feedback for a remote camera-orientation writer.
// Compare each fresh camera sample to the actual command that was sent, not
// to the enemy's moving position. A successful readback is not camera control.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace aim_wolsaw_response {
inline constexpr unsigned kMaximumMisses = 4;
inline constexpr long long kMaximumResponseAgeMs = 350;
// Do not classify a camera write as ineffective on the first render sample.
inline constexpr long long kMinimumNoProgressAgeMs = 80;
inline constexpr float kMinimumCommandDegrees = 1.5f;
// Limit recovery attempts when the target camera ignores otherwise valid
// rotation writes. A successful readback is not permission to write forever.
inline constexpr long long kRetryIntervalMs = 8000;
inline constexpr unsigned kMaximumRecoveryTrials = 2;

inline float angular_error(float yaw, float pitch,
                           float desired_yaw, float desired_pitch) noexcept {
    if (!std::isfinite(yaw) || !std::isfinite(pitch) ||
        !std::isfinite(desired_yaw) || !std::isfinite(desired_pitch))
        return NAN;
    return std::hypot(std::remainder(desired_yaw - yaw, 360.f),
                      desired_pitch - pitch);
}

struct State {
    std::uint64_t sent_sample = 0;
    std::uint32_t target_id = 0;
    long long sent_at_ms = 0;
    float original_error = 0.f;
    float requested_change = 0.f;
    float command_yaw = 0.f;
    float command_pitch = 0.f;
    unsigned misses = 0;
    unsigned recovery_trials = 0;
    long long blocked_at_ms = 0;
    float last_camera_error = NAN;
    bool waiting = false;
    bool blocked = false;
};

enum class Result { NoObservation, Progress, NoProgress, Unsupported };

inline void reset(State& state) noexcept { state = {}; }

// A transient controller/camera transition must not permanently disable the
// writer. Limit retries to avoid repeated ineffective memory writes. Once the
// trial budget is exhausted, only a new session / explicit toggle may reset it.
inline bool retry_if_due(State& state, long long now_ms) noexcept {
    if (!state.blocked || state.recovery_trials >= kMaximumRecoveryTrials ||
        now_ms <= state.blocked_at_ms ||
        now_ms - state.blocked_at_ms < kRetryIntervalMs) return false;
    state.blocked = false;
    state.waiting = false;
    state.misses = 0;
    state.blocked_at_ms = 0;
    state.last_camera_error = NAN;
    ++state.recovery_trials;
    return true;
}

inline Result observe(State& state, std::uint64_t sample,
                      std::uint32_t target, long long now_ms,
                      float camera_yaw, float camera_pitch) noexcept {
    if (state.blocked) return Result::Unsupported;
    if (!state.waiting) return Result::NoObservation;
    if (!sample || !target || target != state.target_id || now_ms <= state.sent_at_ms ||
        now_ms - state.sent_at_ms > kMaximumResponseAgeMs ||
        !std::isfinite(camera_yaw) || !std::isfinite(camera_pitch)) {
        state.waiting = false;
        state.misses = 0;
        return Result::NoObservation;
    }
    if (sample <= state.sent_sample) return Result::NoObservation;
    if (state.requested_change < kMinimumCommandDegrees) {
        state.waiting = false;
        state.misses = 0;
        return Result::NoObservation;
    }
    const float current_error = angular_error(camera_yaw, camera_pitch,
                                              state.command_yaw, state.command_pitch);
    if (!std::isfinite(current_error)) {
        state.waiting = false;
        state.misses = 0;
        return Result::NoObservation;
    }
    state.last_camera_error = current_error;
    const float required_improvement =
        std::max(.25f, std::min(2.f, state.requested_change * .12f));
    if (state.original_error - current_error >= required_improvement) {
        state.waiting = false;
        state.misses = 0;
        state.recovery_trials = 0;
        state.blocked_at_ms = 0;
        return Result::Progress;
    }
    // Give the game's camera update path time to consume the command. An
    // early sample with no change is inconclusive, not a failed action.
    if (now_ms - state.sent_at_ms < kMinimumNoProgressAgeMs)
        return Result::NoObservation;
    state.waiting = false;
    if (++state.misses >= kMaximumMisses) {
        state.blocked = true;
        state.blocked_at_ms = now_ms;
        return Result::Unsupported;
    }
    return Result::NoProgress;
}

inline bool begin(State& state, std::uint64_t sample,
                  std::uint32_t target, long long now_ms,
                  float initial_yaw, float initial_pitch,
                  float command_yaw, float command_pitch) noexcept {
    if (state.blocked || !sample || !target || now_ms <= 0) return false;
    const float error = angular_error(initial_yaw, initial_pitch,
                                      command_yaw, command_pitch);
    if (!std::isfinite(error) || error < 0.f) return false;
    state.sent_sample = sample;
    state.target_id = target;
    state.sent_at_ms = now_ms;
    state.original_error = error;
    state.requested_change = error;
    state.command_yaw = command_yaw;
    state.command_pitch = command_pitch;
    state.waiting = true;
    return true;
}
} // namespace aim_wolsaw_response
