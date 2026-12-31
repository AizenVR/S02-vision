#pragma once
#include <cstdint>

// Pure, testable guardrails. Spectator rendering may outlive the local actor;
// combat may not. No remote-memory access is performed in this module.
namespace spectator_esp_policy {
inline bool retain_local(uint32_t previous_id, bool in_current_roster,
                         bool same_network_id, bool same_team) {
    return previous_id != 0 && in_current_roster && same_network_id && same_team;
}
inline bool use_camera_reference(uint32_t previous_local_id, int verified_team,
                                 bool actor_alive, bool actor_position_valid) {
    return previous_local_id != 0 &&
        (verified_team == 1 || verified_team == 2) &&
        actor_alive && actor_position_valid;
}
// A dead local player has a valid NetObject but no usable live transform.
// Keep its identity for life-state checks, but acquire a living spectator
// anchor for read-only ESP camera/geometry sampling.
inline bool local_camera_usable(bool present, bool health_valid, int health,
                                bool position_valid) noexcept {
    return present && health_valid && health > 0 && position_valid;
}
inline uint64_t camera_reference(uint64_t local, bool local_usable,
                                 uint64_t spectator_anchor) noexcept {
    return local_usable ? local : spectator_anchor;
}
// A previous native main-camera address is not proof that the camera is
// still valid after death. Only CURRENTLY validated candidates may suppress
// the camera fallback path.
inline bool needs_camera_fallback(bool current_native_candidate) noexcept {
    return !current_native_candidate;
}
// The ESP's fast geometry sampling must continue while spectating.
// A camera reference is a read-only transform source, NEVER a local owner.
struct LiveRefreshPlan {
    bool enabled{false};
    uint64_t local_to_verify{0};
    uint32_t local_id_to_verify{0};
};
inline LiveRefreshPlan live_refresh_plan(uint64_t local, uint32_t local_id,
                                         uint64_t camera_reference, uint32_t camera_reference_id,
                                         bool spectator_active) noexcept {
    if (!camera_reference || !camera_reference_id) return {};
    if (local) {
        // An owned player may be verified only against its own camera reference.
        if (!local_id || local != camera_reference || local_id != camera_reference_id)
            return {};
        return {true, local, local_id};
    }
    // The game removed our character from the registry during death/replay.
    // Permit read-only ESP sampling, but do not claim the teammate/opponent is us.
    if (spectator_active) return {true, 0, 0};
    return {};
}
inline bool enable_combat_candidate(bool configured, bool local_alive,
                                   bool local_actor_present) {
    return configured && local_alive && local_actor_present;
}
inline bool render_esp(bool process_valid, bool roster_valid,
                       bool verified_team, bool current_camera) {
    return process_valid && roster_valid && verified_team && current_camera;
}
} // namespace spectator_esp_policy
