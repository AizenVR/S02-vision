#pragma once
// Classifies a validated recoil field without reading or writing process memory.
// A game's return to the original baseline is a normal refresh, not a conflict.
#include <cmath>

namespace recoil_refresh_policy {
enum class Step { Invalid, AlreadyZero, FirstWrite, Refresh, Conflict };
inline Step classify(float observed, bool owned, float original) noexcept {
    if (!std::isfinite(observed) || std::fabs(observed) > 10000.f)
        return Step::Invalid;
    if (!owned) return observed == 0.f ? Step::AlreadyZero : Step::FirstWrite;
    if (!std::isfinite(original) || std::fabs(original) > 10000.f || original == 0.f)
        return Step::Invalid;
    if (observed == 0.f) return Step::AlreadyZero;
    return observed == original ? Step::Refresh : Step::Conflict;
}
} // namespace recoil_refresh_policy
