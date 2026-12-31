#pragma once
// Independent, read-only two-axis angle check adapted from the reference
// aim_math::angles_to. This does not write any camera or network fields.
#include "wolsaw_aim_core.hpp"
#include <algorithm>
#include <cmath>

namespace aim_reference_axes {
struct Delta { float yaw = 0.f, pitch = 0.f; bool valid = false; };
inline Delta to_target(wolsaw_aim::Vec3 eye, wolsaw_aim::Vec3 forward,
                       wolsaw_aim::Vec3 target) noexcept {
    if (!wolsaw_aim::finite(eye) || !wolsaw_aim::finite(target) ||
        !wolsaw_aim::normalize(forward)) return {};
    wolsaw_aim::Vec3 delta{target.x - eye.x, target.y - eye.y, target.z - eye.z};
    if (!wolsaw_aim::finite(delta)) return {};
    const float horizontal = std::hypot(delta.x, delta.z);
    const float forward_horizontal = std::hypot(forward.x, forward.z);
    if (horizontal <= .001f || forward_horizontal <= .001f) return {};
    constexpr float degrees = wolsaw_aim::kRadToDeg;
    const float yaw = std::remainder((std::atan2(delta.x, delta.z) -
                                     std::atan2(forward.x, forward.z)) * degrees, 360.f);
    const float pitch = (std::atan2(forward.y, forward_horizontal) -
                         std::atan2(delta.y, horizontal)) * degrees;
    if (!std::isfinite(yaw) || !std::isfinite(pitch)) return {};
    return {yaw, pitch, true};
}
inline float disagreement(const Delta& reference,
                          const wolsaw_aim::Solution& current) noexcept {
    if (!reference.valid || !current.valid) return NAN;
    const float yaw = std::remainder(current.requested_yaw - current.current_yaw, 360.f);
    const float pitch = current.requested_pitch - current.current_pitch;
    return std::hypot(std::remainder(reference.yaw - yaw, 360.f),
                      reference.pitch - pitch);
}
} // namespace aim_reference_axes
