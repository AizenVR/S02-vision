#pragma once
// Bounded, presentation-only weather overlays. No target process reads.
#include "cfg.hpp"
#include "imgui.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace reference_visuals {
namespace ambient_detail {
struct Flake {
    float x = 0.f;
    float y = 0.f;
    float speed = 0.f;
    float drift = 0.f;
    float size = 0.f;
};
inline std::uint32_t random_state = 0x7B35D9A1u;
inline float random_unit() {
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return static_cast<float>(random_state & 0xFFFFu) / 65535.f;
}
inline Flake make_flake(bool snow, bool initial) {
    Flake f;
    f.x = random_unit();
    f.y = initial ? random_unit() : -random_unit() * 0.1f;
    f.speed = snow ? 0.065f + random_unit() * 0.14f : 0.6f + random_unit() * 0.7f;
    f.drift = snow ? (random_unit() - 0.5f) * 0.06f : -0.16f;
    f.size = snow ? 1.f + random_unit() * 2.0f : 10.f + random_unit() * 12.f;
    return f;
}
inline std::array<Flake, 128> rain{};
inline std::array<Flake, 128> snow{};
inline bool rain_initialized = false;
inline bool snow_initialized = false;
inline void reset() {
    rain_initialized = false;
    snow_initialized = false;
}
}

inline void render_ambient(bool foreground_game, const ImVec2 viewport,
                           float delta_seconds, bool reduced_detail = false) {
    if (!foreground_game || viewport.x < 100.f || viewport.y < 100.f) return;
    if (!cfg::ambient::rain && !cfg::ambient::snow) return;
    if (!std::isfinite(delta_seconds) || delta_seconds <= 0.f) return;
    const float dt = std::clamp(delta_seconds, 0.f, 0.05f);
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (cfg::ambient::rain) {
        if (!ambient_detail::rain_initialized) {
            for (auto& f : ambient_detail::rain) f = ambient_detail::make_flake(false, true);
            ambient_detail::rain_initialized = true;
        }
        const int count = reduced_detail
            ? std::max(4, std::clamp(cfg::ambient::rain_count, 8, 128) / 2)
            : std::clamp(cfg::ambient::rain_count, 8, 128);
        const int alpha = static_cast<int>(255.f * std::clamp(cfg::ambient::rain_opacity, 0.f, 1.f));
        const ImU32 color = IM_COL32(174, 203, 240, alpha);
        for (int i = 0; i < count; ++i) {
            auto& f = ambient_detail::rain[static_cast<size_t>(i)];
            f.x += f.drift * dt;
            f.y += f.speed * dt;
            if (f.y > 1.05f || f.x < -0.06f) f = ambient_detail::make_flake(false, false);
            const ImVec2 p(f.x * viewport.x, f.y * viewport.y);
            dl->AddLine(p, ImVec2(p.x + f.drift * f.size, p.y + f.size), color, 1.f);
        }
    }
    if (cfg::ambient::snow) {
        if (!ambient_detail::snow_initialized) {
            for (auto& f : ambient_detail::snow) f = ambient_detail::make_flake(true, true);
            ambient_detail::snow_initialized = true;
        }
        const int count = reduced_detail
            ? std::max(4, std::clamp(cfg::ambient::snow_count, 8, 128) / 2)
            : std::clamp(cfg::ambient::snow_count, 8, 128);
        const int alpha = static_cast<int>(255.f * std::clamp(cfg::ambient::snow_opacity, 0.f, 1.f));
        const ImU32 color = IM_COL32(232, 239, 249, alpha);
        for (int i = 0; i < count; ++i) {
            auto& f = ambient_detail::snow[static_cast<size_t>(i)];
            f.x += f.drift * dt;
            f.y += f.speed * dt;
            if (f.y > 1.04f || f.x < -0.03f || f.x > 1.03f)
                f = ambient_detail::make_flake(true, false);
            dl->AddCircleFilled(ImVec2(f.x * viewport.x, f.y * viewport.y), f.size, color, 8);
        }
    }
}
} // namespace reference_visuals
