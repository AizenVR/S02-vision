#pragma once
// Wolsaw-style frame-oriented command rate. Every command requires a fresh
// direct camera sample; do not spin or repeat remote writes in one frame.
#include <cstdint>
namespace aim_wolsaw_frame {
inline constexpr long long kMinimumWriteIntervalMs = 32;
inline constexpr long long kFailedSinkRetryMs = 400;
struct State {
    long long last_write_ms = 0;
    long long last_attempt_ms = 0;
    long long last_sink_failure_ms = 0;
    std::uint64_t last_camera = 0;
    std::uint64_t last_sample = 0;
};
inline void reset(State& state) noexcept { state = {}; }
inline bool eligible(const State& state, long long now_ms,
                     std::uint64_t camera, std::uint64_t sample_id,
                     long long sample_age_ms, int source) noexcept {
    if (source != 1 || !camera || !sample_id || now_ms <= 0 ||
        sample_age_ms < 0 || sample_age_ms > 150) return false;
    if (state.last_sink_failure_ms &&
        (now_ms < state.last_sink_failure_ms ||
         now_ms - state.last_sink_failure_ms < kFailedSinkRetryMs)) return false;
    if (state.last_attempt_ms && now_ms < state.last_attempt_ms) return false;
    if (state.last_attempt_ms && now_ms - state.last_attempt_ms < kMinimumWriteIntervalMs) return false;
    // A camera resolver can reuse the same native address after resetting its
    // sample sequence. A strict <= comparison would freeze aim until the new
    // counter caught up to the old one (potentially hundreds of frames).
    // Equal samples are still rejected; a lower sample id is a new epoch.
    if (state.last_camera == camera && sample_id == state.last_sample) return false;
    return true;
}
inline void attempted(State& state, long long now_ms) noexcept {
    state.last_attempt_ms = now_ms;
}
inline void failed_sink(State& state, long long now_ms) noexcept {
    state.last_sink_failure_ms = now_ms;
}
inline void committed(State& state, long long now_ms,
                      std::uint64_t camera, std::uint64_t sample_id) noexcept {
    state.last_write_ms = now_ms;
    state.last_attempt_ms = now_ms;
    state.last_sink_failure_ms = 0;
    state.last_camera = camera;
    state.last_sample = sample_id;
}
} // namespace aim_wolsaw_frame
