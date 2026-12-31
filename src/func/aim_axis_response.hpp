#pragma once
// Separate camera-axis observations. Controller readback is not camera movement;
// this diagnostic evaluates fresh camera samples after a command was issued.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace aim_axis_response {
inline constexpr long long kObserveMinimumMs = 80;
inline constexpr long long kObserveDeadlineMs = 350;
inline constexpr float kCommandMinimumDeg = .6f;
inline constexpr float kImprovementMinimumDeg = .25f;

enum class Axis { NotCommanded, Improved, NoResponse };
struct Verdict {
    bool ready = false;
    Axis yaw = Axis::NotCommanded;
    Axis pitch = Axis::NotCommanded;
    float yaw_before = 0.f, yaw_after = 0.f;
    float pitch_before = 0.f, pitch_after = 0.f;
};
struct State {
    bool pending = false;
    std::uint64_t sample = 0;
    std::uint32_t target = 0;
    long long issued_ms = 0;
    float before_yaw = 0.f, before_pitch = 0.f;
    float wanted_yaw = 0.f, wanted_pitch = 0.f;
    bool commanded_yaw = false, commanded_pitch = false;
};
inline void reset(State& state) noexcept { state = {}; }
inline float yaw_error(float current, float requested) noexcept {
    return std::fabs(std::remainder(requested - current, 360.f));
}
inline float pitch_error(float current, float requested) noexcept {
    return std::fabs(requested - current);
}
inline bool start(State& state, std::uint64_t sample,
                  std::uint32_t target, long long now_ms,
                  float from_yaw, float from_pitch,
                  float to_yaw, float to_pitch) noexcept {
    if (state.pending || !sample || !target || now_ms <= 0 ||
        !std::isfinite(from_yaw) || !std::isfinite(from_pitch) ||
        !std::isfinite(to_yaw) || !std::isfinite(to_pitch)) return false;
    const float yaw = yaw_error(from_yaw, to_yaw);
    const float pitch = pitch_error(from_pitch, to_pitch);
    if (!std::isfinite(yaw) || !std::isfinite(pitch) ||
        (yaw < kCommandMinimumDeg && pitch < kCommandMinimumDeg)) return false;
    state = {true, sample, target, now_ms, yaw, pitch, to_yaw, to_pitch,
             yaw >= kCommandMinimumDeg, pitch >= kCommandMinimumDeg};
    return true;
}
inline Verdict observe(State& state, std::uint64_t sample,
                       std::uint32_t target, long long now_ms,
                       float current_yaw, float current_pitch) noexcept {
    Verdict output{};
    if (!state.pending) return output;
    if (target != state.target || now_ms < state.issued_ms) {
        reset(state);
        return output;
    }
    if (sample <= state.sample || !std::isfinite(current_yaw) ||
        !std::isfinite(current_pitch)) return output;
    const auto elapsed = now_ms - state.issued_ms;
    if (elapsed < kObserveMinimumMs) return output;
    output.yaw_before = state.before_yaw;
    output.pitch_before = state.before_pitch;
    output.yaw_after = yaw_error(current_yaw, state.wanted_yaw);
    output.pitch_after = pitch_error(current_pitch, state.wanted_pitch);
    const bool yaw_improved = state.commanded_yaw &&
        (output.yaw_before - output.yaw_after >= kImprovementMinimumDeg);
    const bool pitch_improved = state.commanded_pitch &&
        (output.pitch_before - output.pitch_after >= kImprovementMinimumDeg);
    if (elapsed < kObserveDeadlineMs &&
        (!state.commanded_yaw || yaw_improved) &&
        (!state.commanded_pitch || pitch_improved)) {
        // Both commanded axes improved on the observed camera sample.
    } else if (elapsed < kObserveDeadlineMs) {
        return {};
    }
    output.ready = true;
    output.yaw = state.commanded_yaw ?
        (yaw_improved ? Axis::Improved : Axis::NoResponse) : Axis::NotCommanded;
    output.pitch = state.commanded_pitch ?
        (pitch_improved ? Axis::Improved : Axis::NoResponse) : Axis::NotCommanded;
    reset(state);
    return output;
}
inline const char* axis_name(Axis value) noexcept {
    switch (value) {
        case Axis::Improved: return "improved";
        case Axis::NoResponse: return "no_response";
        default: return "not_commanded";
    }
}
} // namespace aim_axis_response
