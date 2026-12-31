#pragma once

#include <cmath>

// The older game profile stores look-related float pairs at +0x20/+0x24.
// The supplied newer dump also contains a two-float aim snapshot (pme)
// at +0x10/+0x14. Treat the new layout only as a discovery candidate:
// matching values do NOT establish that a field is writable camera input.
namespace look_pitch_pairs {

// A paired candidate can be stored in either order. Keep each layout's
// companion within its own two-float block; +0x10/+0x14 MUST NOT be
// validated against the legacy +0x20/+0x24 block.
inline constexpr int paired_other_offset(int pitch_offset) noexcept {
    switch (pitch_offset) {
        case 0x10: return 0x14;
        case 0x14: return 0x10;
        case 0x20: return 0x24;
        case 0x24: return 0x20;
        default: return -1;
    }
}

// A probe is not proof of camera control if the view continued drifting
// after the candidate field was restored. Require the observed view to
// return close to its baseline, not merely within several degrees.
inline bool probe_returned_to_baseline(float before, float changed,
                                       float restored) noexcept {
    if (!std::isfinite(before) || !std::isfinite(changed) ||
        !std::isfinite(restored)) return false;
    const float delta = changed - before;
    return std::fabs(delta) > 1.1f && std::fabs(delta) < 12.f &&
           std::fabs(restored - before) < .5f;
}

inline bool candidate_float(float value) noexcept {
    return std::isfinite(value) && std::fabs(value) <= 180.f;
}

inline bool matches_pitch(float value, float pitch) noexcept {
    return candidate_float(value) && candidate_float(pitch) &&
           std::fabs(std::fabs(value) - std::fabs(pitch)) < .55f;
}

inline bool matches_yaw(float value, float yaw) noexcept {
    return candidate_float(value) && std::isfinite(yaw) &&
           (std::fabs(std::remainder(value - yaw, 360.f)) < 4.f ||
            std::fabs(std::remainder(value + yaw, 360.f)) < 4.f);
}

// emit(offset_of_pitch, paired_with_yaw).
// A new or unverified layout is only considered when BOTH values track the
// measured view; the existing legacy layout may still use weak candidates.
template <typename Emit>
inline void find(float first, float second, int first_offset,
                 float pitch, float yaw, bool allow_weak, Emit emit) {
    if (!candidate_float(first) || !candidate_float(second)) return;
    const bool first_pitch = matches_pitch(first, pitch);
    const bool second_pitch = matches_pitch(second, pitch);
    const bool first_yaw = matches_yaw(first, yaw);
    const bool second_yaw = matches_yaw(second, yaw);
    if (first_pitch && (allow_weak || second_yaw))
        emit(first_offset, second_yaw);
    if (second_pitch && (allow_weak || first_yaw))
        emit(first_offset + 4, first_yaw);
}

} // namespace look_pitch_pairs
