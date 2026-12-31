#pragma once
#include "aim_touch_plan.hpp"
#include <algorithm>
#include <cmath>

namespace aim_screen_control {
struct Target { float x{}, y{}; bool valid = false; };
inline aim_touch_plan::Swipe plan(float screen_width, float screen_height,
                                 Target projected, float step_fraction) noexcept {
    if (!projected.valid || !std::isfinite(screen_width) ||
        !std::isfinite(screen_height) || !std::isfinite(projected.x) ||
        !std::isfinite(projected.y) || !std::isfinite(step_fraction) ||
        step_fraction <= 0.f || step_fraction > 1.f ||
        screen_width < 320.f || screen_height < 240.f ||
        projected.x < 0.f || projected.x > screen_width ||
        projected.y < 0.f || projected.y > screen_height) return {};
    const float dx = (projected.x - screen_width * .5f) * step_fraction;
    const float dy = (projected.y - screen_height * .5f) * step_fraction;
    return aim_touch_plan::plan(screen_width, screen_height, dx, dy, 1.f);
}
} // namespace aim_screen_control
