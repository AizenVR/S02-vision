#pragma once
#include <algorithm>
#include <cmath>

namespace esp_box_geometry {
struct Box {
    float left{}, top{}, right{}, bottom{};
};
inline bool make(float x, float y_top, float y_bottom, float half_width,
                 Box& out) noexcept {
    out = {};
    if (!std::isfinite(x) || !std::isfinite(y_top) ||
        !std::isfinite(y_bottom) || !std::isfinite(half_width) ||
        y_bottom < y_top || half_width < 0.f) return false;
    const float center = y_top + (y_bottom - y_top) * .5f;
    const float half_height = std::max(1.f, (y_bottom - y_top) * .5f - 1.f);
    const float hw = std::max(1.f, half_width);
    const Box b{x - hw, center - half_height, x + hw, center + half_height};
    if (!std::isfinite(b.left) || !std::isfinite(b.top) ||
        !std::isfinite(b.right) || !std::isfinite(b.bottom) ||
        b.left >= b.right || b.top >= b.bottom) return false;
    out = b;
    return true;
}
// Keep fill within the track, even for subpixel heights.
inline float fill_top(float top, float bottom, float fraction) noexcept {
    if (!std::isfinite(top) || !std::isfinite(bottom) || bottom < top)
        return 0.f;
    if (!std::isfinite(fraction)) return bottom;
    // Interpolate in double to avoid overflow with finite float endpoints.
    const double value = static_cast<double>(bottom) -
        (static_cast<double>(bottom) - top) * std::clamp(fraction, 0.f, 1.f);
    return static_cast<float>(std::clamp(value, double(top), double(bottom)));
}
inline int scaled_alpha(unsigned alpha, float factor) noexcept {
    if (!std::isfinite(factor)) return 0;
    return static_cast<int>(std::min(alpha, 255u) * std::clamp(factor, 0.f, 1.f));
}
}
