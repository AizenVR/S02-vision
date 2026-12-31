#pragma once
// Port of xuwyx_project/Cheat/Features/Combat/Source/aim.cpp:
// make_aim_rotations(), using the explicit pitch-X / yaw-Y convention.
// These are LOCAL math values, not game-memory pointers or input channels.
// The final orientation is Yaw * Pitch in the Unity +Y-up convention.
#include <cmath>

namespace aim_xuwyx_two_axis {
inline constexpr float kHalfRad = 0.008726646259971647884f;
struct Quaternion { float x{}, y{}, z{}, w{1.f}; };
struct Rotations { Quaternion pitch{}, yaw{}, view{}; };

inline Quaternion multiply(const Quaternion& a, const Quaternion& b) noexcept {
    return {a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y,
            a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x,
            a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w,
            a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z};
}

inline bool finite(const Quaternion& q) noexcept {
    return std::isfinite(q.x) && std::isfinite(q.y) &&
           std::isfinite(q.z) && std::isfinite(q.w);
}

inline bool make_rotations(float pitch_degrees, float yaw_degrees,
                           Rotations& output) noexcept {
    // Both axes originate in the AL camera solver. This function rejects
    // unbounded input rather than passing NaNs or overflow to the writer.
    if (!std::isfinite(pitch_degrees) || !std::isfinite(yaw_degrees) ||
        std::fabs(pitch_degrees) > 89.5f || std::fabs(yaw_degrees) > 360.f)
        return false;
    const float hp = pitch_degrees * kHalfRad;
    const float hy = yaw_degrees * kHalfRad;
    const Quaternion pitch{std::sin(hp), 0.f, 0.f, std::cos(hp)};
    const Quaternion yaw{0.f, std::sin(hy), 0.f, std::cos(hy)};
    const Quaternion view = multiply(yaw, pitch);
    if (!finite(pitch) || !finite(yaw) || !finite(view)) return false;
    output = {pitch, yaw, view};
    return true;
}

// Independent evidence that a quaternion readback contains the requested
// pitch. This DOES NOT imply that the game camera consumed a vertical input.
inline bool pitch_present_in_readback(const Quaternion& observed,
                                      float requested_degrees,
                                      float tolerance_degrees = 0.75f) noexcept {
    if (!finite(observed) || !std::isfinite(requested_degrees) ||
        !std::isfinite(tolerance_degrees) || tolerance_degrees <= 0.f) return false;
    const float sin_pitch = 2.f * (observed.w*observed.x - observed.y*observed.z);
    const float observed_pitch = -std::asin(std::fmax(-1.f,std::fmin(1.f,-sin_pitch))) *
                                 57.29577951308232f;
    return std::isfinite(observed_pitch) &&
           std::fabs(observed_pitch - requested_degrees) <= tolerance_degrees;
}
} // namespace aim_xuwyx_two_axis
