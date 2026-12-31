
// ================================================================================
// Find more on @imguisource_bot | @ImGui_Source_FIXNEY | @il2cpp_src
// ================================================================================

#pragma once

#include "game.hpp"
#include "esp_projection_guard.hpp"
#include "../other/vector3.h"
#include "../ui/theme/theme.hpp"
#include "imgui.h"
#include <cmath>

inline Vector4 matrix_multiply(const matrix& m, const Vector4& v) noexcept {
    const float* a = reinterpret_cast<const float*>(&m);
    return Vector4(
        a[0] * v.x + a[4] * v.y + a[8] * v.z + a[12] * v.w,
        a[1] * v.x + a[5] * v.y + a[9] * v.z + a[13] * v.w,
        a[2] * v.x + a[6] * v.y + a[10] * v.z + a[14] * v.w,
        a[3] * v.x + a[7] * v.y + a[11] * v.z + a[15] * v.w);
}

inline bool world_to_screen(const Vector3& pos, const matrix& view, const matrix& projection, ImVec2& out) noexcept {
    // Keep AL1's two-matrix camera convention and its near-plane rejection.
    // Reject non-finite input/output before any coordinate reaches ImGui.
    const auto invalid = [&out]() noexcept {
        out = ImVec2(-10000.f, -10000.f);
        return false;
    };
    if (!esp_projection_guard::valid_world(pos.x,pos.y,pos.z) ||
        !esp_projection_guard::valid_screen(g_sw,g_sh)) return invalid();
    const Vector4 camera = matrix_multiply(view, Vector4(pos.x, pos.y, pos.z, 1.f));
    if (!std::isfinite(camera.z) || -camera.z <= 0.05f) return invalid();
    const Vector4 clip = matrix_multiply(projection, camera);
    if (!esp_projection_guard::valid_clip(clip.w,clip.x,clip.y)) return invalid();
    const float nx = clip.x / clip.w;
    const float ny = clip.y / clip.w;
    const float x = (nx + 1.f) * 0.5f * g_sw;
    const float y = (1.f - ny) * 0.5f * g_sh;
    if (!esp_projection_guard::projected(x,y,g_sw,g_sh)) return invalid();
    out = ImVec2(x,y);
    return true;
}

inline float calculate_distance(const Vector3& a, const Vector3& b) noexcept {
    float dx = a.x - b.x;
    float dy = a.y - b.y;
    float dz = a.z - b.z;
    return sqrtf(dx * dx + dy * dy + dz * dz);
}
