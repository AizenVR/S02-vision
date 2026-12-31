// Menu palette and layout scaling.
#pragma once
#include "imgui.h"
#include "imgui_internal.h"
#include <string>
#include <algorithm>
#include <cmath>
#include <unordered_map>

inline float g_sw, g_sh;

namespace ui {

namespace clr {
    // ---- surfaces ----------------------------------------------------------
    inline ImVec4 bg           = ImVec4(0.f, 0.f, 0.f, 1.f); // #000000 options background
    inline ImVec4 bg_two       = ImVec4( 24/255.f,  24/255.f,  24/255.f, 1.f); // #181818
    inline ImVec4 sidebar      = ImVec4( 15/255.f,  15/255.f,  15/255.f, 1.f); // #0F0F0F
    inline ImVec4 subtab_bg    = ImVec4( 22/255.f,  22/255.f,  22/255.f, 1.f); // #161616
    inline ImVec4 panel        = ImVec4( 29/255.f,  29/255.f,  29/255.f, 1.f); // #1D1D1D selected tab
    inline ImVec4 widget       = ImVec4( 34/255.f,  34/255.f,  34/255.f, 1.f);
    inline ImVec4 card         = ImVec4(0.f, 0.f, 0.f, 1.f); // #000000 model preview background

    // ---- text --------------------------------------------------------------
    inline ImVec4 text_bright  = ImVec4(240/255.f, 240/255.f, 240/255.f, 1.f); // #F0F0F0 Expire, group header
    inline ImVec4 text         = ImVec4(214/255.f, 214/255.f, 214/255.f, 1.f); // #D6D6D6 selected / labels
    inline ImVec4 text_light   = ImVec4(214/255.f, 214/255.f, 214/255.f, 1.f);
    inline ImVec4 text_dim     = ImVec4(109/255.f, 109/255.f, 109/255.f, 1.f); // #6D6D6D unselected
    inline ImVec4 text_faint   = ImVec4( 56/255.f,  56/255.f,  56/255.f, 1.f); // #383838 version line
    inline ImVec4 value        = ImVec4(114/255.f, 114/255.f, 114/255.f, 1.f); // #727272 slider value

    // ---- controls ----------------------------------------------------------
    inline ImVec4 check        = ImVec4(199/255.f, 198/255.f, 204/255.f, 1.f); // #C7C6CC checkmark
    inline ImVec4 track        = ImVec4( 42/255.f,  42/255.f,  42/255.f, 1.f); // #2A2A2A slider track
    inline ImVec4 handle       = ImVec4(1.f, 1.f, 1.f, 1.f);
    inline ImVec4 control_red  = ImVec4(233/255.f, 40/255.f, 55/255.f, 1.f);
    inline ImVec4 swatch_off   = ImVec4( 64/255.f,  64/255.f,  64/255.f, 1.f); // #404040 neutral pill

    // ---- lines -------------------------------------------------------------
    inline ImVec4 border       = ImVec4(1.f, 1.f, 1.f, 0.07f);
    inline ImVec4 border_light = ImVec4(1.f, 1.f, 1.f, 0.13f);
    inline ImVec4 border_dark  = ImVec4(0.f, 0.f, 0.f, 1.f);

    // ---- accent and complete menu palette ----------------------------------
    inline ImVec4 accent       = ImVec4(0.f, 0.f, 0.f, 1.f);
    inline ImVec4 accent_light = ImVec4(1.f, 1.f, 1.f, 1.f);
    inline ImVec4 accent_dark  = ImVec4(0.23f, 0.23f, 0.23f, 1.f);
    inline ImVec4 logo_tint    = ImVec4(1.f, 1.f, 1.f, 1.f);
    inline void apply_accent() noexcept {
        auto f=[](float x){ return std::isfinite(x) ? std::clamp(x,0.f,1.f) : 0.78f; };
        accent=ImVec4(f(accent.x),f(accent.y),f(accent.z),1.f);
        const auto tone=[](const ImVec4& c,float base,float intensity) {
            return ImVec4(std::clamp(base + c.x*intensity,0.f,1.f),
                          std::clamp(base + c.y*intensity,0.f,1.f),
                          std::clamp(base + c.z*intensity,0.f,1.f),1.f);
        };
        // Recompute from constants, never from previous frame's tinted surfaces.
        bg          = tone(accent,.010f,.080f);
        bg_two      = tone(accent,.035f,.125f);
        sidebar     = tone(accent,.018f,.155f);
        subtab_bg   = tone(accent,.028f,.170f);
        panel       = tone(accent,.044f,.250f);
        widget      = tone(accent,.055f,.175f);
        card        = tone(accent,.012f,.110f);
        track       = tone(accent,.036f,.125f);
        accent_light = tone(accent,.32f,.68f);
        accent_dark  = tone(accent,.012f,.30f);
        const float luminance = .2126f * accent.x + .7152f * accent.y + .0722f * accent.z;
        // A dark or black accent must never darken the white logo.
        logo_tint = luminance < .22f ? ImVec4(1.f, 1.f, 1.f, 1.f)
                                      : tone(accent, .25f, .75f);
        control_red = luminance < .16f ? ImVec4(233/255.f,40/255.f,55/255.f,1.f)
                                       : tone(accent, .10f, .90f);
        handle      = accent_light;
        check       = accent_light;
        border       = ImVec4(accent.x*.58f,accent.y*.58f,accent.z*.58f,.23f);
        border_light = ImVec4(accent.x*.85f,accent.y*.85f,accent.z*.85f,.44f);

    }
    inline void apply_imgui_style() noexcept {
        if (!ImGui::GetCurrentContext()) return;
        ImVec4* colors=ImGui::GetStyle().Colors;
        colors[ImGuiCol_WindowBg]=bg;
        colors[ImGuiCol_ChildBg]=bg_two;
        colors[ImGuiCol_PopupBg]=sidebar;
        colors[ImGuiCol_Border]=border_light;
        colors[ImGuiCol_Button]=widget;
        colors[ImGuiCol_ButtonHovered]=panel;
        colors[ImGuiCol_ButtonActive]=accent_dark;
        colors[ImGuiCol_FrameBg]=widget;
        colors[ImGuiCol_FrameBgHovered]=panel;
        colors[ImGuiCol_FrameBgActive]=accent_dark;
        colors[ImGuiCol_CheckMark]=accent_light;
        colors[ImGuiCol_SliderGrab]=accent_light;
        colors[ImGuiCol_SliderGrabActive]=logo_tint;
        colors[ImGuiCol_Header]=panel;
        colors[ImGuiCol_HeaderHovered]=panel;
        colors[ImGuiCol_HeaderActive]=accent_dark;
        colors[ImGuiCol_Separator]=border;
    }


    // ---- feature colour defaults, also sampled from the reference pills ----
    inline ImVec4 pill_green   = ImVec4( 90/255.f, 165/255.f, 108/255.f, 1.f); // #5AA56C
    inline ImVec4 pill_red     = ImVec4(0.90f, 0.90f, 0.90f, 1.f); // neutral panel
    inline ImVec4 pill_orange  = ImVec4(168/255.f,  96/255.f,  56/255.f, 1.f); // #A86038
}

namespace rad {
    inline constexpr float window  = 36.f; // menu and preview card
    inline constexpr float tab     = 13.f;  // sidebar pill
    inline constexpr float pill    = 4.f;  // colour swatch
}

namespace style {
    inline std::unordered_map<std::string, float> anims;
    inline std::unordered_map<std::string, ImVec4> anim_colors;
    inline float content_w = 0.f;
    inline float content_alpha = 1.f;
    inline bool popup_open = false;
    inline std::string active_popup = "";
    // Responsive menu metrics in pixels. This scale is updated once per frame
    // from the actual viewport size, not a fixed 1920x1080 assumption.
    inline float ui_scale = 1.f;
    inline float dp(float value) { return value * ui_scale; }
    inline float S = 2.5f;

    void tick();
    float anim(const std::string& id, float tgt, float spd = 12.f);
    ImVec4 anim_col(const std::string& id, const ImVec4& tgt, float spd = 12.f);
    ImU32 col(const ImVec4& c, float a = 1.f);
    bool popup();
    void close();
    void popups();
}

}
