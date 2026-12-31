#pragma once
// Independent visible-target selection for the external Automatic Fire.
// Visibility must be established by a validated line-of-sight adapter;
// screen projection alone never proves that the player is visible.
#include <cmath>
#include <cstdint>
#include <limits>

namespace curtis_auto_fire_visible {
struct Target {
    std::uint32_t id = 0;
    float distance = 0.f;
    bool on_screen = false;
    bool clear_line_of_sight = false;
};
struct Choice {
    std::uint32_t id = 0;
    float distance = std::numeric_limits<float>::infinity();
};

inline bool consider(Choice& choice, const Target& target,
                     float max_distance) noexcept {
    if (!target.id || !target.on_screen || !target.clear_line_of_sight ||
        !std::isfinite(target.distance) || target.distance < 0.f ||
        !std::isfinite(max_distance) || max_distance <= 0.f ||
        target.distance > max_distance) return false;
    if (target.distance < choice.distance ||
        (target.distance == choice.distance &&
         (!choice.id || target.id < choice.id))) {
        choice = {target.id, target.distance};
        return true;
    }
    return false;
}
} // namespace curtis_auto_fire_visible
