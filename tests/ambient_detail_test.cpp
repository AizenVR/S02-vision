#include "../src/ui/ambient_effects.hpp"
#include <cassert>

static int draw(bool reduced) {
    ImGuiIO& io = ImGui::GetIO();
    io.DeltaTime = 1.f / 60.f;
    ImGui::NewFrame();
    reference_visuals::render_ambient(true, io.DisplaySize, io.DeltaTime, reduced);
    const int n = ImGui::GetBackgroundDrawList()->VtxBuffer.Size;
    ImGui::Render();
    return n;
}
int main() {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(2340, 1080);
    unsigned char* rgba = nullptr;
    int w = 0, h = 0;
    io.Fonts->GetTexDataAsRGBA32(&rgba, &w, &h);
    cfg::ambient::rain = true;
    cfg::ambient::snow = false;
    cfg::ambient::rain_count = 128;
    const int full = draw(false);
    const int reduced = draw(true);
    assert(full > 0);
    assert(reduced > 0);
    assert(reduced * 2 == full);
    cfg::ambient::rain = false;
    cfg::ambient::snow = true;
    cfg::ambient::snow_count = 128;
    const int snow_full = draw(false);
    const int snow_reduced = draw(true);
    assert(snow_full > 0);
    assert(snow_reduced * 2 == snow_full);
    ImGui::DestroyContext();
}
