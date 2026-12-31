#pragma once
#include <cstdint>

// Per-weapon, per-session ammo state. The caller supplies already validated
// observations and decides whether a write is allowed.
namespace ammo_refill_policy {
struct State {
    int pid = -1;
    uint64_t library = 0;
    uint64_t player = 0;
    uint32_t player_id = 0;
    uint64_t weapon = 0;
    uint32_t weapon_id = 0;
    // Highest valid magazine count observed for the current weapon identity.
    // Do not reduce this baseline as rounds are fired.
    uint16_t magazine = 0;
    bool primed = false;
};
inline void clear(State& s) { s = {}; }
inline bool observe(State& s, int pid, uint64_t lib,
                    uint64_t player, uint32_t player_id,
                    uint64_t weapon, uint32_t weapon_id,
                    uint16_t ammo, uint16_t& desired) {
    desired = 0;
    if (pid <= 0 || !lib || !player || !player_id ||
        !weapon || weapon_id < 1 || weapon_id > 4095 || ammo > 300) {
        clear(s);
        return false;
    }
    if (!s.primed || s.pid != pid || s.library != lib || s.player != player ||
        s.player_id != player_id || s.weapon != weapon || s.weapon_id != weapon_id) {
        // An empty weapon does not reveal its capacity: never invent a value.
        s = {pid, lib, player, player_id, weapon, weapon_id, ammo, ammo != 0};
        return false;
    }
    // A legitimate reload can reveal a greater valid baseline.
    if (ammo > s.magazine) { s.magazine = ammo; return false; }
    if (ammo == s.magazine) return false;

    // In the previous policy a drop of >8 rounds lowered the baseline. This
    // made the claimed refill drift from 30 to 21, then to 3. Preserve the
    // baseline for the SAME validated weapon even across burst consumption.
    desired = s.magazine;
    return true;
}
} // namespace ammo_refill_policy
