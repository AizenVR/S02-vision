#pragma once
// Rendering orientation belongs to the viewport, not to Android's rotation
// enum. Native portrait display readings can coexist with a landscape EGL
// surface during launch, especially when a landscape overlay is requested.
#include <cmath>
namespace overlay_viewport_policy {
inline bool is_landscape(float width, float height) {
    return std::isfinite(width) && std::isfinite(height) &&
           width > 0.f && height > 0.f && width > height;
}
}
