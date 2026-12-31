#pragma once
// Validates the actual IL2CPP owner names before any game-state write.
#include "il2cpp_meta.hpp"
#include "offsets_authoritative_110.hpp"
#include <cstdint>
#include <string>

namespace weapon_part_identity {
enum class State { Ready, Unreadable, WrongOwner };
struct Result {
    State state = State::Unreadable;
    std::string observed_part;
    std::string observed_weapon;
};
template <class Reader>
Result verify(std::uint64_t part_class, std::uint64_t weapon_class, Reader&& read) {
    astra::il2cpp_meta::Identity part{}, weapon{};
    const bool a = astra::il2cpp_meta::class_identity(
        part_class, astra::offsets::class_layout::kName,
        astra::offsets::class_layout::kNamespace, read, part);
    const bool b = astra::il2cpp_meta::class_identity(
        weapon_class, astra::offsets::class_layout::kName,
        astra::offsets::class_layout::kNamespace, read, weapon);
    Result result{};
    if (a) result.observed_part = part.name;
    if (b) result.observed_weapon = weapon.name;
    if (!a || !b) result.state = State::Unreadable;
    else if (part.name != "uyg" || weapon.name != "jrx") result.state = State::WrongOwner;
    else result.state = State::Ready;
    return result;
}
}
