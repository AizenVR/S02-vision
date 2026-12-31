#pragma once
// World-space target angles for AL's Unity +Z-forward, +Y-up coordinate frame.
// Unlike screen-space correction, this remains exact when yaw and pitch differ
// simultaneously. The routine only calculates angles; it does NOT identify a
// writable camera input channel.
#include <cmath>
#include <algorithm>

namespace aim_world_angles {
constexpr float kDegreesPerRadian = 57.2957795130823209f;

struct Angles {
    float yaw = 0.f;
    float pitch = 0.f;
    bool valid = false;
};

inline Angles direction(float dx, float dy, float dz, float current_yaw) noexcept {
    if (!std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(dz) ||
        !std::isfinite(current_yaw)) return {};
    const float planar = std::hypot(dx, dz);
    const float distance = std::hypot(planar, dy);
    if (!std::isfinite(distance) || distance < .01f || distance > 100000.f)
        return {};
    // A nearly vertical target has no defined yaw: keep the camera's yaw.
    const float yaw = planar > .001f
        ? std::remainder(std::atan2(dx, dz) * kDegreesPerRadian, 360.f)
        : std::remainder(current_yaw, 360.f);
    // Positive pitch looks down (Unity rotation about +X); up is negative.
    const float pitch = std::clamp(-std::atan2(dy, planar) * kDegreesPerRadian,
                                   -89.f, 89.f);
    return {yaw, pitch, true};
}
} // namespace aim_world_angles
