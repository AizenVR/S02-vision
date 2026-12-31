#pragma once
// Ring dimensions from already projected, verified head and neck bones.
#include <algorithm>
#include <cmath>

namespace skeleton_head_ring {
struct Circle {
    float x{}, y{}, radius{};
    bool valid{};
};
inline Circle outline(float hx, float hy, float nx, float ny,
                      float viewport_width, float viewport_height) noexcept {
    if (!std::isfinite(hx) || !std::isfinite(hy) ||
        !std::isfinite(nx) || !std::isfinite(ny) ||
        !std::isfinite(viewport_width) || !std::isfinite(viewport_height) ||
        viewport_width < 100.f || viewport_height < 100.f ||
        hx < 0.f || hx > viewport_width || hy < 0.f || hy > viewport_height)
        return {};
    const float separation = std::hypot(hx - nx, hy - ny);
    if (!std::isfinite(separation) || separation < .001f) return {};
    return {hx, hy, std::clamp(separation * 1.12f, 5.f, 44.f), true};
}
}
