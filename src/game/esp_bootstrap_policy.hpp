#pragma once
#include <cmath>
#include <cstdint>
#include <cstddef>

// Cold-start validation is intentionally distinct from the 220 ms live ESP
// geometry TTL. A roster worker may perform a multi-actor transform search,
// so its earliest (verified) entries cannot be discarded solely because
// they are older than one render frame. Live geometry still expires quickly.
namespace esp_bootstrap_policy {
constexpr long long kRosterMaxAgeMs = 3000;

inline bool roster_entry_usable(uint32_t id, bool still_in_registry,
                                long long sampled_at, long long now) noexcept {
    return id != 0 && still_in_registry && sampled_at > 0 && now >= sampled_at &&
           (now - sampled_at <= kRosterMaxAgeMs);
}

// The draw thread and the roster worker sample different moments. Reject a
// cross-snapshot merge when the live selected list has replaced the worker's
// local actor or a majority of its entries. Do not mistake a race for absent
// players, and do not keep rejected entries as live ESP geometry.
inline bool roster_requires_resample(size_t sampled, size_t missing,
                                     size_t local_sampled, size_t local_accepted) noexcept {
    if (sampled == 0 || missing == 0) return false;
    if (local_sampled > 0 && local_accepted == 0) return true;
    return sampled >= 3 && missing > sampled / 2;
}

// Main-camera discovery is independent of whether a playable enemy snapshot
// has arrived. Do not reject the engine's validated main-camera chain just
// because the initial local transform is incorrect or enemies are not yet
// projected. Unknown far-away cameras still require a projected actor.
inline bool camera_usable(bool spectator, bool verified_main_chain,
                          float camera_distance, int projected_actors) noexcept {
    if (!std::isfinite(camera_distance) || camera_distance < 0.f) return false;
    if (spectator || verified_main_chain) return true;
    return camera_distance < 30.f || projected_actors > 0;
}
}
