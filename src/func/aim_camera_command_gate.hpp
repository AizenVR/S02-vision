#pragma once
// Only apply one command per fresh direct camera sample. A sample read twice
// is one observation, not two independent frames or independent inputs.
#include <cstdint>

namespace aim_camera_command_gate {
struct State {
    std::uint64_t camera = 0;
    std::uint64_t sample_id = 0;
};

inline bool allowed(const State& state, std::uint64_t camera,
                    std::uint64_t sample_id, long long age_ms,
                    int source) noexcept {
    if (!camera || !sample_id || age_ms < 0 || age_ms > 150 ||
        (source != 1 && source != 2)) return false;
    // A fallback matrix may not provide independent sample updates; keep its
    // legacy path, but never use fallback to assert direct-camera response.
    if (source == 1 && state.camera == camera &&
        sample_id <= state.sample_id) return false;
    return true;
}
inline void committed(State& state, std::uint64_t camera,
                      std::uint64_t sample_id) noexcept {
    state.camera = camera;
    state.sample_id = sample_id;
}
} // namespace aim_camera_command_gate
