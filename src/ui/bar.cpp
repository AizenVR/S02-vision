
// ================================================================================
// Source archive verified by @imguisource_bot
// Channels:
// - ImGui Source (t.me/ImGui_Source_FIXNEY)
// - shit src 🧨 (t.me/il2cpp_src)
// ================================================================================

#include "bar.hpp"
#include "theme/theme.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include <cmath>

namespace ui::bar {
    static float lrp(float a, float b, float t) { return a + (b - a) * t; }
    static float ease(float t) { return -(cosf(3.14159265f * t) - 1.f) / 2.f; }

    // Shared across the bottom-bar tap and the menu X button. The bar owns
    // the open/closed state; g_open and g_alpha are only derived outputs.
    static bool bar_closed = true;
    static float last_toggle_at = 0.f;

    void request_close() {
        bar_closed = true;
        last_toggle_at = ImGui::GetTime();
    }

    void set_game_alpha(float a) { g_game_alpha = a; }
    float game_alpha() { return g_game_alpha; }

    void render() {
        if (g_game_alpha < 0.001f) return;

        ImGuiIO& io = ImGui::GetIO();
        static float prog = 0.f;

        float ct = ImGui::GetTime();

        // Make the bottom handle easy to tap on different resolutions.
        const float sc = ImClamp(ImMin(g_sw / 1600.f, g_sh / 720.f), 0.65f, 1.6f);
        // Compact visual handle, but keep an independent finger-friendly hit box.
        const float bw = ImClamp(240.f * sc, 128.f, ImMax(128.f, g_sw - 32.f));
        const float bh = ImClamp(5.5f * sc, 4.f, 9.f);

        ImRect r(
            ImVec2((g_sw * 0.5f) - (bw * 0.5f), g_sh - bh - 10.f),
            ImVec2((g_sw * 0.5f) + (bw * 0.5f), g_sh - 10.f)
        );

        // Keep bar hit-target below the menu's reserved safe zone.
        // The larger original zone (100px tall) overlapped the panel.
        const float touch_pad_x = 26.f * sc;
        const float touch_pad_top = 36.f * sc;
        ImVec2 wp(r.Min.x - touch_pad_x, r.Min.y - touch_pad_top);
        ImVec2 ws(bw + 2.f * touch_pad_x, bh + touch_pad_top);

        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 1.f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::SetNextWindowPos(wp);
        ImGui::SetNextWindowSize(ws);
        ImGui::Begin("##bar", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize);
        if (ImGui::InvisibleButton("##b", ws)) {
            if (ct - last_toggle_at >= 0.15f) {
                bar_closed = !bar_closed;
                last_toggle_at = ct;
            }
        }
        ImGui::End();
        ImGui::PopStyleVar(2);

        float tgt = bar_closed ? 0.f : 1.f;
        float spd = 12.f * io.DeltaTime;
        if (prog < tgt) prog = ImMin(prog + spd, tgt);
        else if (prog > tgt) prog = ImMax(prog - spd, tgt);
        prog = ImClamp(prog, 0.f, 1.f);

        g_alpha = ease(prog);
        g_open = g_alpha > 0.2f;

        ImDrawList* dl = ImGui::GetForegroundDrawList();
        int ba = static_cast<int>(64 * g_game_alpha);
        if (ba > 0) {
            dl->AddRectFilled(r.Min, r.Max, IM_COL32(255, 255, 255, ba), 20.f);
        }
    }
}
