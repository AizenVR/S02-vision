#pragma once
// Simplified aim controls shared by profile restore, UI and runtime.
// Keep hidden legacy options deterministic, without overriding Fire Check.
// The shot gate is a user-visible setting and must retain its value.
#include "../ui/cfg.hpp"
#include "aim_multi_bone.hpp"
#include <algorithm>
#include <cmath>

namespace aim_simple_controls {
inline constexpr float kMaxSmoothingMs = 200.f;
inline void normalize() noexcept {
    cfg::aim::sticky_target = true;
    cfg::aim::require_bone = false;
    cfg::aim::target_mode = 0;
    cfg::aim::bone_mask = aim_multi_bone::sanitize(cfg::aim::bone_mask);
    cfg::aim::bone = aim_multi_bone::first(cfg::aim::bone_mask);
    if (!std::isfinite(cfg::aim::smooth_ms)) cfg::aim::smooth_ms = 100.f;
    cfg::aim::smooth_ms = std::clamp(cfg::aim::smooth_ms, 0.f, kMaxSmoothingMs);
}
} // namespace aim_simple_controls
