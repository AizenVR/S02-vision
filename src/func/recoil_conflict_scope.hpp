#pragma once
// Pure ownership scope for a changed, game-owned recoil field.
// Missing/unverified weapon reads must keep the hold; validated weapon or
// actor replacement releases the hold without altering process memory.
#include <cstdint>

namespace recoil_conflict_scope {
struct Key {
    int pid = -1;
    uint64_t base = 0, epoch = 0, local = 0, weapon = 0;
    uint32_t net_id = 0;
};
inline bool valid(const Key& key) noexcept {
    return key.pid > 0 && key.base != 0 && key.epoch != 0 &&
           key.local != 0 && key.weapon != 0 && key.net_id != 0;
}
inline bool still_held(const Key& recorded, const Key& current,
                       bool current_weapon_verified) noexcept {
    if (!valid(recorded)) return false;
    if (!valid(current)) return true;
    if (recorded.pid != current.pid || recorded.base != current.base ||
        recorded.epoch != current.epoch || recorded.local != current.local ||
        recorded.net_id != current.net_id) return false;
    if (!current_weapon_verified) return true;
    return recorded.weapon == current.weapon;
}
} // namespace recoil_conflict_scope
