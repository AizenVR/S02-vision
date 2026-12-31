#pragma once
#include <cstdint>

// Read-only inventory test. The 1.1.0 metadata describes uyg::hase (+0x28)
// as yhn, containing List<jrx> at +0x10. Each jrx stores WeaponId at +0x10.
// This is separate from uyg's currently equipped weapon at +0x80.
namespace bomb_inventory {
enum class State : unsigned char { Unknown, Absent, Present };

// is_bomb_id returns +1 for Bomb, 0 for another known weapon, and -1
// when the game's WeaponIds static mapping has not been resolved.
template<class Ptr, class Int, class Exactly, class IsBomb>
State inspect(uint64_t weapon_part, uint64_t inventory_class,
              uint64_t weapon_class,
              Ptr read_ptr, Int read_int, Exactly is_class, IsBomb is_bomb_id) {
    if (!weapon_part || !inventory_class || !weapon_class) return State::Unknown;
    const uint64_t inventory = read_ptr(weapon_part + 0x28); // uyg::hase (yhn)
    if (!inventory || !is_class(inventory, inventory_class)) return State::Unknown;
    const uint64_t list = read_ptr(inventory + 0x10); // yhn::iptu (List<jrx>)
    if (!list) return State::Unknown;
    const int32_t count = read_int(list + 0x18); // List<T>._size
    if (count < 0 || count > 24) return State::Unknown;
    if (count == 0) return State::Absent;
    const uint64_t items = read_ptr(list + 0x10); // List<T>._items
    if (!items) return State::Unknown;
    const int32_t length = read_int(items + 0x18); // Il2CppArray.max_length
    if (length < count || length > 256) return State::Unknown;
    bool any_unknown = false;
    for (int32_t i = 0; i < count; ++i) {
        const uint64_t instance = read_ptr(items + 0x20 + uint64_t(i) * 8);
        if (!instance || !is_class(instance, weapon_class)) return State::Unknown;
        const int32_t weapon_id = read_int(instance + 0x10); // jrx::oqrg
        if (weapon_id < 1 || weapon_id > 4095) return State::Unknown;
        const int classified = is_bomb_id(weapon_id);
        if (classified > 0) return State::Present;
        if (classified < 0) any_unknown = true;
    }
    return any_unknown ? State::Unknown : State::Absent;
}
// The same uyg weapon part also exposes eagl (+0x20): vch. The supplied
// dump describes vch::pusv (+0x10) as rcp<jrx>, a bounded list with a
// managed-array backing. This is a SECOND source for a stashed item. The
// generic rcp layout cannot be independently proven from dump.cs; invalid
// layouts must return Unknown, never an invented Present.
template<class Ptr, class Int, class Exactly, class IsBomb>
State inspect_secondary(uint64_t weapon_part, uint64_t slots_class,
                        uint64_t weapon_class,
                        Ptr read_ptr, Int read_int, Exactly is_class,
                        IsBomb is_bomb_id) {
    if (!weapon_part || !slots_class || !weapon_class) return State::Unknown;
    const uint64_t slots = read_ptr(weapon_part + 0x20); // uyg::eagl (vch)
    if (!slots || !is_class(slots, slots_class)) return State::Unknown;
    const uint64_t storage = read_ptr(slots + 0x10); // vch::pusv (rcp<jrx>)
    if (!storage) return State::Unknown;
    const int32_t count = read_int(storage + 0x18);
    if (count <= 0 || count > 24) return State::Unknown;
    const uint64_t array = read_ptr(storage + 0x10);
    if (!array) return State::Unknown;
    const int32_t length = read_int(array + 0x18);
    if (length < count || length > 256) return State::Unknown;
    bool unknown_id = false;
    for (int32_t index = 0; index < count; ++index) {
        const uint64_t weapon = read_ptr(array + 0x20 + uint64_t(index) * 8);
        if (!weapon || !is_class(weapon, weapon_class)) return State::Unknown;
        const int32_t id = read_int(weapon + 0x10);
        if (id < 1 || id > 4095) return State::Unknown;
        const int kind = is_bomb_id(id);
        if (kind > 0) return State::Present;
        if (kind < 0) unknown_id = true;
    }
    return unknown_id ? State::Unknown : State::Absent;
}

inline State combine(State a, State b) {
    if (a == State::Present || b == State::Present) return State::Present;
    if (a == State::Absent && b == State::Absent) return State::Absent;
    return State::Unknown;
}

}
