#pragma once
// Read-only camera feedback. A successful memory readback is not evidence
// that the real camera has consumed a pitch command. Correlation, when
// reported, is observational and can still include recoil or manual input.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace aim_camera_feedback {
struct State {
    float previous_camera = 0.f;
    float previous_command = 0.f;
    std::uint64_t camera_sample = 0;
    std::uint32_t target_id = 0;
    long long updated_ms = 0;
    bool previous_vertical_input = false;
    bool valid = false;
};

struct Observation {
    float observed_delta = 0.f;
    float requested_delta = 0.f;
    float follow_error = 0.f;
    bool comparable = false;
    bool apparent_follow = false;
};

inline Observation sample(State& state, float camera_pitch, float command_pitch,
                          std::uint64_t camera_sample, std::uint32_t target_id,
                          long long now_ms, bool vertical_input) noexcept {
    Observation out{};
    if (!std::isfinite(camera_pitch) || !std::isfinite(command_pitch) ||
        !camera_sample || !target_id || now_ms <= 0) {
        state = {};
        return out;
    }
    const bool continued = state.valid && state.target_id == target_id &&
                           camera_sample >= state.camera_sample &&
                           now_ms >= state.updated_ms &&
                           now_ms - state.updated_ms <= 250;
    if (!continued) state = {};
    if (continued && camera_sample > state.camera_sample) {
        out.comparable = true;
        out.observed_delta = camera_pitch - state.previous_camera;
        out.requested_delta = state.previous_command - state.previous_camera;
        out.follow_error = std::fabs(state.previous_command - camera_pitch);
        out.apparent_follow = state.previous_vertical_input && vertical_input &&
            std::fabs(out.requested_delta) >= 1.5f &&
            out.observed_delta * out.requested_delta > 0.f &&
            out.follow_error < std::max(1.5f, std::fabs(out.requested_delta) * .25f);
        state.previous_camera = camera_pitch;
        state.camera_sample = camera_sample;
    } else if (!continued) {
        state.previous_camera = camera_pitch;
        state.camera_sample = camera_sample;
    }
    // A single camera sample may have multiple command writes; retain the
    // latest one so the next new camera sample compares against the right aim.
    state.previous_command = command_pitch;
    state.previous_vertical_input = vertical_input;
    state.target_id = target_id;
    state.updated_ms = now_ms;
    state.valid = true;
    return out;
}
} // namespace aim_camera_feedback
