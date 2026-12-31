#include "../src/ui/damage_overlay.hpp"
#include "../src/ui/reference_visuals.hpp"
#include "../src/game/projection.hpp"
#include <cassert>
#include <vector>

namespace {
std::vector<visuals::EnemyData> enemies;
bool camera_ready = true;
matrix view = projection_math::view_from_pose(Vector3(0.f, 0.f, 0.f),
                                              Vector4(0.f, 0.f, 0.f, 1.f));
matrix lens = projection_math::perspective(60.f, 800.f / 600.f);
}
namespace visuals {
const std::vector<EnemyData>& enemies() { return ::enemies; }
bool camera_valid() { return camera_ready; }
CameraTelemetry camera_telemetry() {
    CameraTelemetry result;
    result.age_ms = camera_ready ? 5 : 1000;
    return result;
}
const matrix& view_matrix() { return view; }
const matrix& proj_matrix() { return lens; }
}

static int paint(std::int64_t time, bool active = true, std::uint64_t epoch = 1) {
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(800.f, 600.f);
    io.DeltaTime = 1.f / 60.f;
    ImGui::NewFrame();
    koch_damage_overlay::render(active, io.DisplaySize, time, 10, 0x1000, epoch);
    const int indices = ImGui::GetForegroundDrawList()->IdxBuffer.Size;
    ImGui::Render();
    return indices;
}

int main() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().Fonts->Build();
    cfg::esp::floating_damage = true;
    cfg::esp::damage_marker = true;
    enemies = {{0xABC, Vector3(0.f, 0.f, 10.f), 100, 10.f, 15, 1000}};
    assert(paint(1000) == 0);              // First sample is only a baseline.
    enemies.front().health = 74;
    enemies.front().sampled_at_ms = 1040;
    assert(paint(1045) > 0);               // Popup and marker on a fresh decrease.
    assert(paint(1060) > 0);               // Repeat frame renders the same popup.
    assert(paint(2100) == 0);              // Popup expired, no duplicate event.
    assert(paint(2110, false) == 0);       // Pause clears all state.
    enemies.front().sampled_at_ms = 2120;
    assert(paint(2125) == 0);              // Resume must re-baseline.
    enemies.front().health = 65;
    enemies.front().sampled_at_ms = 2140;
    assert(paint(2145) > 0);
    assert(paint(2160, true, 2) == 0);     // New process/memory epoch resets UI.
    camera_ready = false;
    assert(paint(2190) == 0);              // Invalid camera suppresses overlays.

    cfg::esp::floating_damage = cfg::esp::damage_marker = false;
    camera_ready = true;
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(800.f, 600.f);
    io.DeltaTime = 1.f / 60.f;
    cfg::crosshair::enabled = true;
    ImGui::NewFrame();
    reference_visuals::render_crosshair(true, io.DisplaySize);
    assert(ImGui::GetForegroundDrawList()->IdxBuffer.Size > 0);
    ImGui::Render();
    ImGui::DestroyContext();
    return 0;
}
