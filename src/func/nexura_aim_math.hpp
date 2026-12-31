#pragma once
// Nexura-style target selection and screen-space angular correction.
// Only geometry and interpolation are portable: do NOT use Nexura addresses.
#include <algorithm>
#include <cmath>

namespace nexura_aim {
inline constexpr float kRad = 0.017453292519943295769f;
inline constexpr float kDeg = 57.29577951308232f;

// A vertical field-of-view produces the same focal length in pixel units for
// horizontal and vertical displacement. Prefer the active projection matrix.
inline float focal_pixels(float height, float projection_y_scale, float fallback_vfov) noexcept {
    if (!std::isfinite(height) || height < 1.f) return 0.f;
    if (std::isfinite(projection_y_scale) &&
        std::fabs(projection_y_scale) > .05f && std::fabs(projection_y_scale) < 50.f)
        return (height * .5f) * std::fabs(projection_y_scale);
    if (!std::isfinite(fallback_vfov)) return 0.f;
    const float vfov = std::clamp(fallback_vfov, 1.f, 179.f);
    const float den = std::tan(vfov * .5f * kRad);
    return den > 1e-5f ? (height * .5f) / den : 0.f;
}

// Nexura's configured FOV is the FULL cone width; the circle uses half FOV.
inline float fov_radius_pixels(float full_fov_deg, float focal_px) noexcept {
    if (!std::isfinite(focal_px) || focal_px <= 0.f ||
        !std::isfinite(full_fov_deg)) return 0.f;
    const float half = std::clamp(full_fov_deg, 1.f, 179.f) * .5f * kRad;
    return focal_px * std::tan(half);
}

// The AL configuration uses an angular radius, not a full cone width.
inline float aim_radius_pixels(float radius_deg, float focal_px) noexcept {
    if (!std::isfinite(radius_deg) || radius_deg < 0.f ||
        radius_deg > 89.f) return 0.f;
    return fov_radius_pixels(radius_deg * 2.f, focal_px);
}

struct ScreenError {
    float dx = 0.f;
    float dy = 0.f;
    float distance = 0.f;
    bool valid = false;
};
inline ScreenError error(float screen_x, float screen_y, float width, float height) noexcept {
    if (!std::isfinite(screen_x) || !std::isfinite(screen_y) ||
        !std::isfinite(width) || !std::isfinite(height) ||
        width < 1.f || height < 1.f) return {};
    const float dx = screen_x - width * .5f;
    const float dy = screen_y - height * .5f;
    const float d = std::hypot(dx, dy);
    return {dx, dy, d, std::isfinite(d)};
}

struct AngleDelta { float yaw = 0.f; float pitch = 0.f; bool valid = false; };
inline AngleDelta correction(float dx, float dy, float focal_px) noexcept {
    if (!std::isfinite(dx) || !std::isfinite(dy) ||
        !std::isfinite(focal_px) || focal_px <= 0.f) return {};
    return {std::atan(dx / focal_px) * kDeg,
            std::atan(dy / focal_px) * kDeg, true};
}
}
