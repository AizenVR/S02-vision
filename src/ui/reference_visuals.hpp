#pragma once
// Presentation-only effects adapted from Nexorium. No game memory access.
#include "cfg.hpp"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace reference_visuals {
inline void render_cinematic(const ImVec2 viewport) {
    if (viewport.x <= 0.f || viewport.y <= 0.f) return;
    auto* draw = ImGui::GetBackgroundDrawList();
    if (cfg::cinematic::night) {
        auto tint = cfg::cinematic::tint;
        tint.w = std::clamp(cfg::cinematic::darkness / 100.f, 0.f, 0.75f);
        draw->AddRectFilled(ImVec2(0, 0), viewport, ImGui::ColorConvertFloat4ToU32(tint));
    }
    if (cfg::cinematic::vignette) {
        const auto a = static_cast<int>(std::clamp(cfg::cinematic::edge_strength, 0.f, 85.f) * 2.55f);
        const ImU32 edge = IM_COL32(0, 0, 0, a), clear = IM_COL32(0, 0, 0, 0);
        const float w = viewport.x * .2f, h = viewport.y * .22f;
        draw->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(w, viewport.y), edge, clear, clear, edge);
        draw->AddRectFilledMultiColor(ImVec2(viewport.x - w, 0), viewport, clear, edge, edge, clear);
        draw->AddRectFilledMultiColor(ImVec2(w, 0), ImVec2(viewport.x - w, h), edge, edge, clear, clear);
        draw->AddRectFilledMultiColor(ImVec2(w, viewport.y - h), ImVec2(viewport.x - w, viewport.y), clear, clear, edge, edge);
    }
}
inline void render_crosshair(bool foreground_game, const ImVec2 viewport) {
    if (!cfg::crosshair::enabled || !foreground_game ||
        viewport.x < 100.f || viewport.y < 100.f) return;
    const float size = std::clamp(cfg::crosshair::size, 2.f, 30.f);
    const float gap = std::clamp(cfg::crosshair::gap, 0.f, 16.f);
    const float width = std::clamp(cfg::crosshair::width, .5f, 4.f);
    const auto color = ImGui::ColorConvertFloat4ToU32(cfg::crosshair::color);
    const ImVec2 center(viewport.x * .5f, viewport.y * .5f);
    auto* draw = ImGui::GetForegroundDrawList();
    const auto line = [&](ImVec2 a, ImVec2 b) {
        if (cfg::crosshair::outline)
            draw->AddLine(a, b, IM_COL32(0,0,0,220), width + 2.4f);
        draw->AddLine(a, b, color, width);
    };
    line(ImVec2(center.x-size-gap,center.y), ImVec2(center.x-gap,center.y));
    line(ImVec2(center.x+gap,center.y), ImVec2(center.x+size+gap,center.y));
    line(ImVec2(center.x,center.y-size-gap), ImVec2(center.x,center.y-gap));
    line(ImVec2(center.x,center.y+gap), ImVec2(center.x,center.y+size+gap));
    if (cfg::crosshair::dot) {
        if (cfg::crosshair::outline)
            draw->AddCircleFilled(center, std::max(1.f,width)+1.2f, IM_COL32(0,0,0,220), 12);
        draw->AddCircleFilled(center, std::max(1.f,width), color, 12);
    }
}

inline void render_hud(bool foreground_game, const ImVec2 viewport) {
    if (!cfg::hud::fps || !foreground_game || viewport.x < 180.f || viewport.y < 100.f) return;
    const float fps = ImGui::GetIO().Framerate;
    if (!std::isfinite(fps) || fps < 0.f) return;
    char text[40];
    std::snprintf(text, sizeof(text), "VISION  %.0f FPS", fps);
    auto* draw = ImGui::GetForegroundDrawList();
    const ImVec2 size = ImGui::CalcTextSize(text);
    const ImVec2 min(14.f, 14.f);
    const ImVec2 max(min.x + size.x + 18.f, min.y + size.y + 12.f);
    draw->AddRectFilled(min, max, IM_COL32(15, 15, 15, 215), 8.f);
    draw->AddRect(min, max, IM_COL32(214, 214, 214, 115), 8.f);
    draw->AddText(ImVec2(min.x + 9.f, min.y + 6.f), IM_COL32(240, 240, 240, 255), text);
}
} // namespace reference_visuals
