#pragma once
// UI geometry only: no game memory reads and no dependency on player scans.
#include "silent_target_policy.hpp"
#include <algorithm>
#include <cmath>

namespace silent_fov_overlay {
struct Layout {
    bool valid{};
    bool visible_ring{};
    float cx{};
    float cy{};
    float radius_px{};
};
inline Layout layout(float half_angle, float vfov, float width, float height) {
    Layout out{};
    if (!std::isfinite(width) || !std::isfinite(height) || width <= 0.f || height <= 0.f)
        return out;
    out.cx = width * .5f;
    out.cy = height * .5f;
    out.radius_px = silent_target_policy::radius_px(half_angle, vfov, height);
    out.valid = out.radius_px > 0.f && std::isfinite(out.radius_px);
    // A circle centered at the crosshair is visible if it intersects the
    // viewport rectangle (distance to a corner is the largest intersection).
    out.visible_ring = out.valid && out.radius_px < std::hypot(out.cx, out.cy);
    return out;
}
}
