#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace world_overlay_core {

enum class BombPhase : uint8_t { Unknown, Planting, Planted, Defusing };
struct BombObservation {
    BombPhase phase{BombPhase::Unknown};
    // Values supplied by the game-state adapter, never computed from first sighting.
    float seconds_left{-1.f};
    float defuse_left{-1.f};
    int64_t sampled_ms{};
    uint64_t session{};
};

// Both the phase and the countdown must be verified in the same fresh snapshot.
inline bool bomb_label(const BombObservation& b, uint64_t session, int64_t now_ms,
                       std::string& out) {
    out.clear();
    if (!session || b.session != session || b.sampled_ms <= 0 ||
        now_ms < b.sampled_ms || now_ms - b.sampled_ms > 500) return false;
    const char* name = nullptr;
    float remaining = -1.f;
    switch (b.phase) {
        case BombPhase::Planting: name = "Plantando"; break;
        case BombPhase::Planted: name = "Bomba"; remaining = b.seconds_left; break;
        case BombPhase::Defusing: name = "Desarmando"; remaining = b.defuse_left; break;
        default: return false;
    }
    if (remaining < 0.f) {
        if (b.phase != BombPhase::Planting) return false;
        out = name;
        return true;
    }
    if (!std::isfinite(remaining) || remaining > 120.f) return false;
    char buf[64];
    std::snprintf(buf, sizeof buf, "%s: %.1fs", name, remaining);
    out = buf;
    return true;
}

// Implementations must supply state from validated runtime fields.
// A missing source is reported as unavailable, never as an invented timer.
class BombSource {
public:
    virtual ~BombSource() = default;
    virtual bool sample(BombObservation& out) = 0;
};

} // namespace world_overlay_core
