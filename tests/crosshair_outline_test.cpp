#include "../src/ui/reference_visuals.hpp"
#include <cassert>

static int render(bool enabled, bool outline) {
    cfg::crosshair::enabled = enabled;
    cfg::crosshair::outline = outline;
    cfg::crosshair::dot = true;
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(1280.f, 720.f);
    io.DeltaTime = 1.f / 60.f;
    ImGui::NewFrame();
    reference_visuals::render_crosshair(true, io.DisplaySize);
    const int indices = ImGui::GetForegroundDrawList()->IdxBuffer.Size;
    ImGui::Render();
    return indices;
}

int main() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().Fonts->Build();
    const int without = render(true, false);
    const int with = render(true, true);
    const int off = render(false, true);
    assert(without > 0 && with > without && off == 0);
    ImGui::DestroyContext();
    return 0;
}
