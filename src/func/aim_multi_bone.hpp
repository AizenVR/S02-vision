#pragma once
// Sixteen selectable humanoid bones; one best in-FOV point per actor.
// The mask never permits removing the last active region.
#include <algorithm>
#include <cmath>

namespace aim_multi_bone {
inline constexpr int kCount = 16;
inline constexpr int kAll = (1 << kCount) - 1;

inline int sanitize(int mask) noexcept {
    const int selected = mask & kAll;
    return selected ? selected : 1;
}
inline bool selected(int mask, int index) noexcept {
    return index >= 0 && index < kCount && (sanitize(mask) & (1 << index)) != 0;
}
inline int toggle(int mask, int index) noexcept {
    const int original = sanitize(mask);
    if (index < 0 || index >= kCount) return original;
    const int updated = original ^ (1 << index);
    return updated ? updated : original;
}
inline int first(int mask) noexcept {
    const int value = sanitize(mask);
    for (int index = 0; index < kCount; ++index)
        if (value & (1 << index)) return index;
    return 0;
}
struct Pick {
    int index = -1;
    float error = 0.f;
    bool exact = false;
};
inline bool preferable(const Pick& candidate, const Pick& current) noexcept {
    if (candidate.index < 0 || !std::isfinite(candidate.error) ||
        candidate.error < 0.f) return false;
    if (current.index < 0) return true;
    if (candidate.error < current.error - .0001f) return true;
    if (std::fabs(candidate.error - current.error) <= .0001f &&
        candidate.exact != current.exact) return candidate.exact;
    return false;
}
} // namespace aim_multi_bone
