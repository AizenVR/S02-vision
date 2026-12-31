#include "../src/ui/theme/theme.hpp"
#include "../src/func/esp_box_tint.hpp"
#include <cassert>
#include <cmath>

int main() {
    using namespace ui::clr;
    assert(accent.x == 0.f && accent.y == 0.f && accent.z == 0.f);
    ImGui::CreateContext();
    apply_accent();
    apply_imgui_style();
    assert(bg.x < .05f && sidebar.x < .05f);
    assert(logo_tint.x == 1.f && logo_tint.y == 1.f && logo_tint.z == 1.f);
    // Black palette retains the red body-target markers.
    assert(control_red.x > control_red.y * 3.f);
    const auto tint = esp_box_tint::resolve({.1f,.5f,1.f,1.f},24.f,600.f,true);
    assert(tint.b > tint.g && tint.g > tint.r);
    accent = ImVec4(.3f,.59f,1.f,1.f);
    apply_accent();
    assert(control_red.z > control_red.x);
    assert(logo_tint.z > logo_tint.x);
    accent = ImVec4(0.f,0.f,0.f,1.f);
    apply_accent();
    assert(logo_tint.x == 1.f && logo_tint.y == 1.f && logo_tint.z == 1.f);
    ImGui::DestroyContext();
}
