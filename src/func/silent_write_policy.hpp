#pragma once
// Pure bound checks for an experimental RecoilState writer.
// They do not establish that the game uses this value for hit registration.
#include "silent_angles.hpp"
#include "../game/recoil_layout_standoff110.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace silent_write_policy {
constexpr long long kMaxJobAgeMs = 220;
constexpr long long kMinimumWriteIntervalMs = 80;
constexpr float kMaxAngleDeg = 35.f;
struct PunchPair {
    recoil110::Vec2 previous;
    recoil110::Vec2 actual;
};
static_assert(sizeof(PunchPair) == 16, "RecoilState's two points must be contiguous");
static_assert(offsetof(recoil110::RecoilState, previous_actual_point) == 0x08, "previous point layout");
static_assert(offsetof(recoil110::RecoilState, actual_point) == 0x10, "actual point layout");
inline bool make_pair(silent_angles::Delta angle, float multiplier, PunchPair& out) noexcept {
    if (!angle.valid || !std::isfinite(angle.yaw_deg) || !std::isfinite(angle.pitch_deg) ||
        std::fabs(angle.yaw_deg) > kMaxAngleDeg || std::fabs(angle.pitch_deg) > kMaxAngleDeg ||
        !std::isfinite(multiplier) || multiplier < .05f || multiplier > 100.f) return false;
    // This mapping follows Nexura's recoil-punch convention; shot redirection
    // is NOT guaranteed by a verified memory write.
    const recoil110::Vec2 p{-angle.pitch_deg / multiplier, angle.yaw_deg / multiplier};
    if (!std::isfinite(p.x) || !std::isfinite(p.y) ||
        std::fabs(p.x) > 700.f || std::fabs(p.y) > 700.f) return false;
    out = {p, p};
    return true;
}
inline bool plausible(const PunchPair& pair) noexcept {
    for (float f : {pair.previous.x, pair.previous.y, pair.actual.x, pair.actual.y})
        if (!std::isfinite(f) || std::fabs(f) > 10000.f) return false;
    return true;
}
} // namespace silent_write_policy
