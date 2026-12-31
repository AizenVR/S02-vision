#pragma once

#include "cfg.hpp"
#include "../func/health_delta_tracker.hpp"
#include "../func/visuals.hpp"
#include "../game/projection.hpp"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <vector>

namespace koch_damage_overlay {

// Main-thread adapter: reads only existing validated ESP snapshots and draws via ImGui.
// It never reads or writes target memory, and HP changes are not proof of a local hit.
inline void render(bool active, const ImVec2 viewport, std::int64_t now_ms,
                   int pid, std::uint64_t library, std::uint64_t epoch) {
    struct Popup {
        health_delta_tracker::Event event;
        float lateral_offset;
    };
    static health_delta_tracker::Tracker tracker;
    static std::vector<Popup> popups;
    static std::int64_t last_marker_ms = -1000000;
    static int bound_pid = -1;
    static std::uint64_t bound_library = 0, bound_epoch = 0;

    constexpr std::int64_t kDisplayMs = 1000;
    constexpr std::int64_t kMarkerMs = 250;
    const bool usable = active && pid > 0 && library != 0 &&
        (cfg::esp::floating_damage || cfg::esp::damage_marker) &&
        viewport.x >= 100.f && viewport.y >= 100.f &&
        visuals::camera_valid();
    const auto camera = usable ? visuals::camera_telemetry() : visuals::CameraTelemetry{};
    if (!usable || camera.age_ms < 0 || camera.age_ms > 250 || now_ms <= 0) {
        tracker.reset();
        popups.clear();
        last_marker_ms = -1000000;
        bound_pid = -1;
        bound_library = bound_epoch = 0;
        return;
    }
    if (bound_pid != pid || bound_library != library || bound_epoch != epoch) {
        tracker.reset();
        popups.clear();
        last_marker_ms = -1000000;
        bound_pid = pid;
        bound_library = library;
        bound_epoch = epoch;
    }

    std::vector<health_delta_tracker::Sample> samples;
    const auto& enemies = visuals::enemies();
    samples.reserve(std::min<std::size_t>(enemies.size(),
        health_delta_tracker::Tracker::kMaxActors));
    for (const auto& enemy : enemies) {
        if (samples.size() >= health_delta_tracker::Tracker::kMaxActors) break;
        samples.push_back({enemy.object, enemy.net_id, enemy.health,
                           enemy.sampled_at_ms, enemy.position.x,
                           enemy.position.y, enemy.position.z});
    }

    const auto new_events = tracker.consume(samples, now_ms);
    for (const auto& event : new_events) {
        if (cfg::esp::damage_marker) last_marker_ms = event.detected_ms;
        if (cfg::esp::floating_damage) {
            if (popups.size() >= health_delta_tracker::Tracker::kMaxEvents)
                popups.erase(popups.begin());
            const float offset = static_cast<float>(int(event.network_id % 7u) - 3) * 4.f;
            popups.push_back({event, offset});
        }
    }

    if (!cfg::esp::damage_marker) last_marker_ms = -1000000;

    auto* draw = ImGui::GetForegroundDrawList();
    const auto& view = visuals::view_matrix();
    const auto& projection = visuals::proj_matrix();
    const ImU32 text_shadow = IM_COL32(0, 0, 0, 220);
    for (auto it = popups.begin(); it != popups.end();) {
        const auto elapsed = now_ms - it->event.detected_ms;
        if (!cfg::esp::floating_damage || elapsed < 0 || elapsed >= kDisplayMs) {
            it = popups.erase(it);
            continue;
        }
        const float progress = static_cast<float>(elapsed) / static_cast<float>(kDisplayMs);
        const Vector3 point(it->event.x, it->event.y + 1.65f + progress * 0.65f,
                            it->event.z);
        float x = 0.f, y = 0.f;
        if (projection_math::project(point, view, projection, viewport.x, viewport.y, x, y) &&
            x > 0.f && y > 0.f && x < viewport.x && y < viewport.y) {
            char label[16];
            std::snprintf(label, sizeof(label), "-%d", it->event.hp_loss);
            const ImVec2 label_size = ImGui::CalcTextSize(label);
            const ImVec2 pos(x + it->lateral_offset - label_size.x * .5f,
                             y - label_size.y * .5f);
            const ImVec4 base = cfg::esp::damage_col;
            const float fade = std::clamp(1.f - progress, 0.f, 1.f);
            const ImU32 color = ImGui::ColorConvertFloat4ToU32(
                ImVec4(base.x, base.y, base.z, base.w * fade));
            draw->AddText(ImVec2(pos.x + 1.f, pos.y + 1.f), text_shadow, label);
            draw->AddText(pos, color, label);
        }
        ++it;
    }

    if (cfg::esp::damage_marker && now_ms >= last_marker_ms &&
        now_ms - last_marker_ms < kMarkerMs) {
        const float fade = 1.f - float(now_ms - last_marker_ms) / float(kMarkerMs);
        const ImU32 color = IM_COL32(255, 255, 255, int(240.f * fade));
        const float cx = viewport.x * .5f, cy = viewport.y * .5f;
        constexpr float inner = 4.f, outer = 11.f;
        draw->AddLine(ImVec2(cx - outer, cy - outer), ImVec2(cx - inner, cy - inner), color, 1.8f);
        draw->AddLine(ImVec2(cx + outer, cy - outer), ImVec2(cx + inner, cy - inner), color, 1.8f);
        draw->AddLine(ImVec2(cx - outer, cy + outer), ImVec2(cx - inner, cy + inner), color, 1.8f);
        draw->AddLine(ImVec2(cx + outer, cy + outer), ImVec2(cx + inner, cy + inner), color, 1.8f);
    }
}

} // namespace koch_damage_overlay
