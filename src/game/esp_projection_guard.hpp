#pragma once
// Finite guards inspired by xuwyx projection_math.hpp; standalone/host-testable.
#include <cmath>
namespace esp_projection_guard {
inline bool valid_screen(float width, float height) noexcept {
    return std::isfinite(width) && std::isfinite(height) &&
           width > 0.f && height > 0.f && width <= 32768.f && height <= 32768.f;
}
inline bool valid_world(float x, float y, float z) noexcept {
    return std::isfinite(x) && std::isfinite(y) && std::isfinite(z);
}
inline bool valid_clip(float w, float x, float y) noexcept {
    return std::isfinite(w) && w > .0001f &&
           std::isfinite(x) && std::isfinite(y);
}
inline bool projected(float x, float y, float width, float height) noexcept {
    return valid_screen(width,height) && std::isfinite(x) && std::isfinite(y) &&
           x > -width && x < width*2.f && y > -height && y < height*2.f;
}
}
