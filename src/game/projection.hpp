
// ================================================================================
// TG Links: bot=t.me/imguisource_bot main=t.me/ImGui_Source_FIXNEY extra=t.me/il2cpp_src
// ================================================================================

#pragma once

#include "game.hpp"
#include "../other/vector3.h"
#include <cmath>

// Use the matched VISION game matrix type.
static_assert(sizeof(matrix) == 64);

namespace projection_math {
inline bool finite_position(const Vector3& value) noexcept {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z) &&
           std::fabs(value.x) < 100000.f && std::fabs(value.y) < 100000.f &&
           std::fabs(value.z) < 100000.f;
}

inline Vector4 multiply(const matrix& m, const Vector4& v) noexcept {
    return Vector4(m.m11*v.x + m.m21*v.y + m.m31*v.z + m.m41*v.w,
                   m.m12*v.x + m.m22*v.y + m.m32*v.z + m.m42*v.w,
                   m.m13*v.x + m.m23*v.y + m.m33*v.z + m.m43*v.w,
                   m.m14*v.x + m.m24*v.y + m.m34*v.z + m.m44*v.w);
}

inline Vector4 quaternion_product(const Vector4& a, const Vector4& b) noexcept {
    return Vector4(a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y,
                   a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x,
                   a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w,
                   a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z);
}

inline Vector4 unity_euler(const Vector3& degrees) noexcept {
    constexpr float half_radians = 0.008726646259971648f;
    const float x = degrees.x * half_radians;
    const float y = degrees.y * half_radians;
    const float z = degrees.z * half_radians;
    // Quaternion.Euler applies Z, X, Y, so multiplication is qY * qX * qZ.
    return quaternion_product(quaternion_product(
        Vector4(0.f, std::sin(y), 0.f, std::cos(y)),
        Vector4(std::sin(x), 0.f, 0.f, std::cos(x))),
        Vector4(0.f, 0.f, std::sin(z), std::cos(z)));
}

inline Vector3 rotate(const Vector4& q, const Vector3& v) noexcept {
    const Vector3 axis(q.x, q.y, q.z);
    const Vector3 cross = Vector3::Cross(axis, v);
    return v + cross * (2.f * q.w) + Vector3::Cross(axis, cross) * 2.f;
}

inline matrix view_from_pose(const Vector3& position, const Vector4& rotation) noexcept {
    const Vector3 right = rotate(rotation, Vector3(1.f, 0.f, 0.f));
    const Vector3 up = rotate(rotation, Vector3(0.f, 1.f, 0.f));
    const Vector3 forward = rotate(rotation, Vector3(0.f, 0.f, 1.f));
    matrix view{};
    view.m11 = right.x;    view.m21 = right.y;    view.m31 = right.z;
    view.m12 = up.x;       view.m22 = up.y;       view.m32 = up.z;
    view.m13 = -forward.x; view.m23 = -forward.y; view.m33 = -forward.z;
    view.m41 = -Vector3::Dot(right, position);
    view.m42 = -Vector3::Dot(up, position);
    view.m43 = Vector3::Dot(forward, position);
    view.m44 = 1.f;
    return view;
}

inline matrix perspective(float fov, float aspect) noexcept {
    matrix result{};
    if (!std::isfinite(fov) || fov < 1.f || fov > 179.f ||
        !std::isfinite(aspect) || aspect < .1f || aspect > 10.f) return result;
    constexpr float near_plane = .03f, far_plane = 1000.f;
    const float scale = 1.f / std::tan(fov * 0.008726646259971648f);
    result.m11 = scale / aspect;
    result.m22 = scale;
    result.m33 = -(far_plane + near_plane) / (far_plane - near_plane);
    result.m34 = -1.f;
    result.m43 = -(2.f * far_plane * near_plane) / (far_plane - near_plane);
    return result;
}

// Outputs physical display pixels. Failure never leaves a stale screen point.
inline bool project(const Vector3& world, const matrix& view, const matrix& lens,
                    float width, float height, float& x, float& y) noexcept {
    x = y = -10000.f;
    if (!finite_position(world) || !std::isfinite(width) || !std::isfinite(height) ||
        width <= 0.f || height <= 0.f) return false;
    const Vector4 camera = multiply(view, Vector4(world.x, world.y, world.z, 1.f));
    const Vector4 clip = multiply(lens, camera);
    if (!std::isfinite(camera.z) || camera.z >= -.03f ||
        !std::isfinite(clip.w) || clip.w <= .0001f) return false;
    const float screen_x = (clip.x / clip.w + 1.f) * .5f * width;
    const float screen_y = (1.f - clip.y / clip.w) * .5f * height;
    if (!std::isfinite(screen_x) || !std::isfinite(screen_y)) return false;
    x = screen_x; y = screen_y;
    return true;
}
} // namespace projection_math
