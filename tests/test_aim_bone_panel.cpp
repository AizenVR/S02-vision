#include "../src/ui/widgets/aim_bone_panel.hpp"
#include <cassert>
#include <cmath>

int main() {
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1280.f, 1024.f);
    io.DeltaTime = 1.f / 60.f;
    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    assert(pixels && width > 0 && height > 0);

    int mask = 1;
    ImVec2 panel_origin;
    const auto frame = [&](bool clicked, float mouse_x, float mouse_y) {
        io.AddMousePosEvent(mouse_x, mouse_y);
        io.AddMouseButtonEvent(0, clicked);
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0.f, 0.f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(750.f, 960.f), ImGuiCond_Always);
        ImGui::Begin("VISION", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);
        panel_origin = ImGui::GetCursorScreenPos();
        const bool updated = ui::widgets::aim_bone_panel(mask, 1.f);
        ImGui::End();
        ImGui::Render();
        return updated;
    };

    assert(!frame(false, -100.f, -100.f));
    assert(mask == 1); // Only Head enabled by default.

    // The second item is the neck, in the first row / second column.
    const float panel_width = 750.f - ImGui::GetStyle().WindowPadding.x * 2.f;
    const float entry_width = (panel_width - 24.f - 8.f) * .5f;
    const float neck_x = panel_origin.x + 12.f + entry_width + 8.f + 30.f;
    const float neck_y = panel_origin.y + 12.f + 52.f + 8.f + 23.f;
    frame(false, neck_x, neck_y);
    assert(!frame(true, neck_x, neck_y));
    assert(frame(false, neck_x, neck_y));
    assert(mask == 3); // Multiple selection retained.

    // First entry: Head. It cannot be the last deselected body part.
    const float head_x = panel_origin.x + 12.f + 30.f;
    frame(false, head_x, neck_y);
    assert(!frame(true, head_x, neck_y));
    assert(frame(false, head_x, neck_y));
    assert(mask == 2);
    frame(false, neck_x, neck_y);
    assert(!frame(true, neck_x, neck_y));
    assert(!frame(false, neck_x, neck_y));
    assert(mask == 2); // At least one selected part remains.

    ImGui::DestroyContext();
    return 0;
}
