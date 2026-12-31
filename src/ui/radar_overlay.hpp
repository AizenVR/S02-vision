#pragma once
// Lightweight radar: consumes only validated ESP snapshots and view matrix.
#include "cfg.hpp"
#include "imgui.h"
#include "../func/visuals.hpp"
#include "../other/diag.hpp"
#include <algorithm>
#include <cmath>

namespace reference_visuals {
inline void render_radar(bool foreground_game, ImVec2 viewport) {
    if (!foreground_game || !cfg::radar::enabled || viewport.x < 300.f || viewport.y < 220.f ||
        !visuals::camera_valid() || visuals::gameplay_paused()) return;
    const auto camera = visuals::camera_telemetry();
    if (camera.age_ms < 0 || camera.age_ms > 250) return;
    const float size = std::clamp(cfg::radar::size, 96.f, 250.f);
    const float range = std::clamp(cfg::radar::range, 15.f, 250.f);
    const ImVec2 p0(viewport.x - size - 20.f, 20.f);
    if (p0.x < 0.f || p0.y + size > viewport.y) return;
    const ImVec2 p1(p0.x + size, p0.y + size);
    const ImVec2 center(p0.x + size * .5f, p0.y + size * .5f);
    const float radius = size * .5f - 10.f;
    const int style = std::clamp(cfg::radar::style, 0, 2);
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImU32 border = IM_COL32(140, 145, 153, 185);
    if (style == 0) {
        dl->AddCircleFilled(center, radius + 7.f, IM_COL32(12, 13, 17, 205), 48);
        dl->AddCircle(center, radius + 7.f, border, 48, 1.3f);
        dl->AddCircle(center, radius * .5f, IM_COL32(210, 210, 210, 33), 40);
    } else {
        dl->AddRectFilled(p0, p1, IM_COL32(12, 13, 17, 205), 9.f);
        dl->AddRect(p0, p1, border, 9.f);
        if (style == 1) {
            for (int n = 1; n < 4; ++n) {
                const float x = p0.x + size * n * .25f;
                const float y = p0.y + size * n * .25f;
                dl->AddLine(ImVec2(x, p0.y), ImVec2(x, p1.y), IM_COL32(255, 255, 255, 14));
                dl->AddLine(ImVec2(p0.x, y), ImVec2(p1.x, y), IM_COL32(255, 255, 255, 14));
            }
        }
    }
    dl->AddLine(ImVec2(center.x, center.y - radius), ImVec2(center.x, center.y + radius),
                IM_COL32(180, 180, 180, 28));
    dl->AddLine(ImVec2(center.x - radius, center.y), ImVec2(center.x + radius, center.y),
                IM_COL32(180, 180, 180, 28));

    // Column-major view matrix. A direction uses w=0 to avoid translation.
    const float* v = reinterpret_cast<const float*>(&visuals::view_matrix());
    const Vector3 local = visuals::local_position();
    const float right_norm = std::sqrt(v[0] * v[0] + v[4] * v[4] + v[8] * v[8]);
    const float forward_norm = std::sqrt(v[2] * v[2] + v[6] * v[6] + v[10] * v[10]);
    if (!std::isfinite(right_norm) || !std::isfinite(forward_norm) ||
        right_norm < .5f || forward_norm < .5f) return;
    const long long now = diag::now_ms();
    int shown = 0;
    for (const auto& enemy : visuals::enemies()) {
        if (shown >= 32) break;
        if (enemy.health <= 0 || enemy.sampled_at_ms <= 0 ||
            now - enemy.sampled_at_ms < 0 || now - enemy.sampled_at_ms > 450) continue;
        const float dx = enemy.position.x - local.x;
        const float dy = enemy.position.y - local.y;
        const float dz = enemy.position.z - local.z;
        if (!std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(dz)) continue;
        const float right = v[0] * dx + v[4] * dy + v[8] * dz;
        const float forward = v[2] * dx + v[6] * dy + v[10] * dz;
        if (!std::isfinite(right) || !std::isfinite(forward)) continue;
        float rx = right / range;
        float ry = forward / range;
        const float dist = std::hypot(rx, ry);
        if (dist > 1.f) { rx /= dist; ry /= dist; }
        const ImVec2 point(center.x + rx * radius, center.y + ry * radius);
        const ImU32 color = enemy.health > 50 ? IM_COL32(240, 220, 190, 245)
                                         : IM_COL32(249, 115, 100, 245);
        if (style == 1)
            dl->AddQuadFilled(ImVec2(point.x, point.y-4.f), ImVec2(point.x+4.f, point.y),
                              ImVec2(point.x, point.y+4.f), ImVec2(point.x-4.f, point.y), color);
        else if (style == 2) {
            const float angle = std::atan2(ry, rx);
            const auto coord = [&](float a, float length) {
                return ImVec2(point.x + std::cos(a) * length,
                              point.y + std::sin(a) * length);
            };
            dl->AddTriangleFilled(coord(angle, 6.f), coord(angle + 2.4f, 4.f),
                                  coord(angle - 2.4f, 4.f), color);
        } else dl->AddCircleFilled(point, 3.5f, color, 12);
        ++shown;
    }
    dl->AddTriangleFilled(ImVec2(center.x, center.y - 7.f),
                          ImVec2(center.x - 5.f, center.y + 5.f),
                          ImVec2(center.x + 5.f, center.y + 5.f), IM_COL32(235, 237, 240, 255));
}
} // namespace reference_visuals
