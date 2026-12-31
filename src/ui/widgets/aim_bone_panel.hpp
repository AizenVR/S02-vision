#pragma once

// Always-visible VISION body-target selector. Drawn without ImGui's default
// header/checkbox widgets, so platform accents cannot recolor the selection.
#include "../theme/theme.hpp"
#include "../../func/aim_multi_bone.hpp"
#include "../../func/vibehack_aim_core.hpp"
#include "imgui.h"
#include <algorithm>
#include <cstdio>

namespace ui::widgets {

inline ImU32 aim_bone_ink(const ImVec4& c, float alpha) noexcept {
    return ImGui::ColorConvertFloat4ToU32(ImVec4(
        c.x, c.y, c.z,
        std::clamp(c.w * alpha * style::content_alpha, 0.f, 1.f)));
}

inline bool aim_bone_panel(int& mask, float alpha) {
    mask = aim_multi_bone::sanitize(mask);
    if (alpha <= 0.01f || ImGui::GetCurrentWindow()->SkipItems) return false;

    const float available = ImMax(1.f, ImGui::GetContentRegionAvail().x);
    const float padding = style::dp(12.f);
    const float gap = style::dp(8.f);
    const float row_height = style::dp(46.f);
    const float heading_height = style::dp(52.f);
    const int columns = available >= style::dp(420.f) ? 2 : 1;
    const int rows = (aim_multi_bone::kCount + columns - 1) / columns;
    const float entry_width = ImMax(1.f, (available - padding * 2.f - gap * (columns - 1)) / columns);
    const float panel_height = padding * 2.f + heading_height + gap +
                               rows * row_height + (rows - 1) * gap;

    const ImVec2 origin = ImGui::GetCursorScreenPos();
    // Reserve the entire panel in the menu's scroll region: no collapse and no
    // nested list scrollbar hiding the remaining body parts.
    ImGui::Dummy(ImVec2(available, panel_height));
    const ImVec2 restore_cursor = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float radius = style::dp(12.f);
    const ImVec4 surface = clr::bg;
    const ImVec4 entry_surface = clr::bg;
    const ImVec4 muted(104.f / 255.f, 104.f / 255.f, 104.f / 255.f, 1.f);
    const ImVec4 white(239.f / 255.f, 239.f / 255.f, 239.f / 255.f, 1.f);
    const ImVec4 selected_color = clr::control_red;

    dl->AddRectFilled(origin, ImVec2(origin.x + available, origin.y + panel_height),
                      aim_bone_ink(surface, alpha), radius);
    dl->AddRect(origin, ImVec2(origin.x + available, origin.y + panel_height),
                aim_bone_ink(clr::border_light, alpha), radius, 0, style::dp(1.f));
    dl->AddRectFilled(ImVec2(origin.x + padding, origin.y + padding + style::dp(8.f)),
                      ImVec2(origin.x + padding + style::dp(3.f),
                             origin.y + padding + heading_height - style::dp(8.f)),
                      aim_bone_ink(selected_color, alpha), style::dp(2.f));
    dl->AddText(ImVec2(origin.x + padding + style::dp(15.f),
                       origin.y + padding + style::dp(14.f)),
                aim_bone_ink(white, alpha), "PARTES DO CORPO");

    int selected_count = 0;
    for (int i = 0; i < aim_multi_bone::kCount; ++i)
        selected_count += aim_multi_bone::selected(mask, i) ? 1 : 0;
    char count_text[32];
    std::snprintf(count_text, sizeof(count_text), "%d / %d",
                  selected_count, aim_multi_bone::kCount);
    const float count_width = ImGui::CalcTextSize(count_text).x;
    dl->AddText(ImVec2(origin.x + available - padding - count_width,
                       origin.y + padding + style::dp(14.f)),
                aim_bone_ink(muted, alpha), count_text);

    bool changed = false;
    ImGui::PushID("vision_body_target_panel");
    for (int i = 0; i < aim_multi_bone::kCount; ++i) {
        const int row = i / columns;
        const int column = i % columns;
        const ImVec2 p(origin.x + padding + column * (entry_width + gap),
                       origin.y + padding + heading_height + gap + row * (row_height + gap));
        const ImVec2 q(p.x + entry_width, p.y + row_height);

        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(i);
        const bool pressed = ImGui::InvisibleButton("##body_part", ImVec2(entry_width, row_height));
        if (pressed) {
            const int updated = aim_multi_bone::toggle(mask, i);
            changed |= updated != mask;
            mask = updated;
        }
        const bool selected = aim_multi_bone::selected(mask, i);
        const bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();

        dl->AddRectFilled(p, q,
                          aim_bone_ink(entry_surface, alpha), style::dp(12.f));
        dl->AddRect(p, q,
                    aim_bone_ink(selected ? selected_color : (hovered ? clr::border_light : clr::border), alpha),
                    style::dp(12.f), 0, selected ? style::dp(1.5f) : style::dp(1.f));

        // The small red circle is the always-visible "•" selection marker.
        const ImVec2 dot(p.x + style::dp(16.f), p.y + row_height * .5f);
        if (selected)
            dl->AddCircleFilled(dot, style::dp(4.f), aim_bone_ink(selected_color, alpha), 16);
        else
            dl->AddCircle(dot, style::dp(3.5f), aim_bone_ink(muted, alpha),
                          16, style::dp(1.f));
        const char* name = vibehack_aim::bone_choices[i].label;
        const float name_height = ImGui::CalcTextSize(name).y;
        dl->PushClipRect(ImVec2(p.x + style::dp(28.f), p.y), q, true);
        dl->AddText(ImVec2(p.x + style::dp(29.f),
                           p.y + (row_height - name_height) * .5f),
                    aim_bone_ink(selected ? selected_color : white, alpha), name);
        dl->PopClipRect();
    }
    ImGui::PopID();
    ImGui::SetCursorScreenPos(restore_cursor);
    return changed;
}

} // namespace ui::widgets
