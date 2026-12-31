#pragma once
// Read-only camera feedback for the Wolsaw-style continuous writer.
// Observation is diagnostic: the target build must establish that a particular
// rotation sink actually controls the camera before its effect can be asserted.
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace aim_wolsaw_observer {
inline constexpr long long kFirstObservationMs = 80;
inline constexpr long long kMaximumObservationMs = 350;
inline constexpr float kMinimumCommandDegrees = 1.5f;
struct State {
    std::uint64_t camera_sample = 0;
    std::uint32_t target_id = 0;
    long long sent_at_ms = 0;
    float initial_error = 0.f;
    float desired_yaw = 0.f;
    float desired_pitch = 0.f;
    unsigned nonresponses = 0;
    bool pending = false;
};
enum class Result { Unobserved, Pending, ApparentResponse, NoResponse };
inline void reset(State& state) noexcept { state = {}; }
inline float difference(float current_yaw, float current_pitch,
                        float target_yaw, float target_pitch) noexcept {
    if (!std::isfinite(current_yaw) || !std::isfinite(current_pitch) ||
        !std::isfinite(target_yaw) || !std::isfinite(target_pitch)) return NAN;
    return std::hypot(std::remainder(target_yaw - current_yaw, 360.f),
                      target_pitch - current_pitch);
}
inline bool start(State& state, std::uint64_t sample_id, std::uint32_t target_id,
                  long long now_ms, float current_yaw, float current_pitch,
                  float desired_yaw, float desired_pitch) noexcept {
    if (state.pending || !sample_id || !target_id || now_ms <= 0) return false;
    const float error = difference(current_yaw, current_pitch, desired_yaw, desired_pitch);
    if (!std::isfinite(error) || error < kMinimumCommandDegrees) return false;
    state.camera_sample = sample_id;
    state.target_id = target_id;
    state.sent_at_ms = now_ms;
    state.initial_error = error;
    state.desired_yaw = desired_yaw;
    state.desired_pitch = desired_pitch;
    state.pending = true;
    return true;
}
inline Result observe(State& state, std::uint64_t camera_sample,
                      std::uint32_t target_id, long long now_ms,
                      float yaw, float pitch) noexcept {
    if (!state.pending) return Result::Unobserved;
    if (!camera_sample || camera_sample <= state.camera_sample ||
        !target_id || target_id != state.target_id ||
        now_ms < state.sent_at_ms || !std::isfinite(yaw) || !std::isfinite(pitch)) {
        if (target_id != state.target_id || now_ms < state.sent_at_ms) state.pending = false;
        return Result::Unobserved;
    }
    const long long elapsed = now_ms - state.sent_at_ms;
    if (elapsed < kFirstObservationMs) return Result::Pending;
    const float error = difference(yaw, pitch, state.desired_yaw, state.desired_pitch);
    if (!std::isfinite(error)) return Result::Unobserved;
    const float improvement = state.initial_error - error;
    const float required = std::max(.25f, std::min(2.f, state.initial_error * .12f));
    if (improvement >= required) {
        state.pending = false;
        state.nonresponses = 0;
        return Result::ApparentResponse;
    }
    if (elapsed < kMaximumObservationMs) return Result::Pending;
    state.pending = false;
    if (state.nonresponses < 1000000u) ++state.nonresponses;
    return Result::NoResponse;
}
} // namespace aim_wolsaw_observer
