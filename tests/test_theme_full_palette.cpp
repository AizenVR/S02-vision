#include "../src/ui/theme/theme.hpp"
#include <cassert>
#include <cmath>

static bool differs(const ImVec4& a, const ImVec4& b) {
    return std::fabs(a.x - b.x) > 0.0001f ||
           std::fabs(a.y - b.y) > 0.0001f ||
           std::fabs(a.z - b.z) > 0.0001f;
}

int main() {
    ImGui::CreateContext();
    ui::clr::accent = ImVec4(.96f,.25f,.31f,1.f);
    ui::clr::apply_accent();
    ui::clr::apply_imgui_style();
    const ImVec4 red_bg = ui::clr::bg;
    const ImVec4 red_sidebar = ui::clr::sidebar;
    const ImVec4 red_widget = ui::clr::widget;
    const ImVec4 red_logo = ui::clr::logo_tint;
    assert(red_sidebar.x > red_sidebar.y);
    assert(red_bg.x > red_bg.z);
    assert(red_logo.x > red_logo.y);
    assert(differs(ui::clr::panel,ui::clr::bg));
    assert(!differs(ImGui::GetStyle().Colors[ImGuiCol_SliderGrab],ui::clr::accent_light));
    assert(!differs(ImGui::GetStyle().Colors[ImGuiCol_WindowBg],red_bg));
    ui::clr::accent = ImVec4(.30f,.59f,1.f,1.f);
    ui::clr::apply_accent();
    ui::clr::apply_imgui_style();
    assert(differs(ui::clr::bg,red_bg));
    assert(differs(ui::clr::sidebar,red_sidebar));
    assert(differs(ui::clr::widget,red_widget));
    assert(differs(ui::clr::logo_tint,red_logo));
    assert(ui::clr::logo_tint.z > ui::clr::logo_tint.x);
    assert(!differs(ImGui::GetStyle().Colors[ImGuiCol_FrameBg],ui::clr::widget));
    assert(!differs(ImGui::GetStyle().Colors[ImGuiCol_PopupBg],ui::clr::sidebar));
    // No accumulation when red is selected again.
    ui::clr::accent = ImVec4(.96f,.25f,.31f,1.f);
    ui::clr::apply_accent();
    assert(!differs(ui::clr::bg,red_bg));
    assert(!differs(ui::clr::logo_tint,red_logo));
    ImGui::DestroyContext();
    return 0;
}
