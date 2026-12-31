#pragma once
#include "game.hpp"
#include "world_overlay_core.hpp"
#include "../ui/cfg.hpp"
#include "../ui/theme/theme.hpp"
#include <imgui.h>
#include <cstdint>
#include <string>

namespace world_probe {

inline int last_pid = -1;
inline uint64_t last_lib = 0;
inline int64_t last_sample_ms = 0;
inline world_overlay_core::BombSource* bomb_source = nullptr;
inline world_overlay_core::BombObservation current_bomb{};

inline void reset() {
    current_bomb = {};
    last_sample_ms = 0;
}

inline void set_bomb_source(world_overlay_core::BombSource* source) {
    bomb_source = source;
    reset();
}

inline void tick(int64_t now_ms) {
    if (last_pid != proc::pid || last_lib != proc::lib) {
        last_pid = proc::pid;
        last_lib = proc::lib;
        reset();
    }
    if (!cfg::world::bomb_timer || !bomb_source || !proc::lib) {
        reset();
        return;
    }
    // The timer is display-only. Limit source polling to 10 Hz; never
    // synthesize an observation when no verified runtime source exists.
    if (last_sample_ms > 0 && now_ms >= last_sample_ms &&
        now_ms - last_sample_ms < 100) return;
    last_sample_ms = now_ms;
    world_overlay_core::BombObservation next{};
    if (bomb_source->sample(next) && next.session == proc::lib)
        current_bomb = next;
    else
        current_bomb = {};
}

inline void draw(int64_t now_ms) {
    if (!cfg::world::bomb_timer) return;
    std::string label;
    if (!world_overlay_core::bomb_label(current_bomb, proc::lib, now_ms, label)) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (!dl) return;
    const ImVec2 size = ImGui::CalcTextSize(label.c_str());
    const ImVec2 pos(g_sw * .5f - size.x * .5f, g_sh * .12f);
    const ImU32 tint = current_bomb.phase == world_overlay_core::BombPhase::Defusing
        ? IM_COL32(90, 225, 115, 255)
        : current_bomb.seconds_left >= 0.f && current_bomb.seconds_left <= 7.f
            ? IM_COL32(255, 70, 70, 255) : IM_COL32(255, 170, 80, 255);
    dl->AddText(ImVec2(pos.x + 1.f, pos.y + 1.f), IM_COL32(0, 0, 0, 180), label.c_str());
    dl->AddText(pos, tint, label.c_str());
}

} // namespace world_probe
