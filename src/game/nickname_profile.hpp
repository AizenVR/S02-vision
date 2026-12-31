#pragma once
#include <cstdint>
#include <string>

// Actor properties (jjw) from dump.cs / offsets.hpp for Standoff2 1.1.0.
// Only accept a nickname when the live object class AND actor identity match.
namespace nickname_profile {
inline constexpr uint64_t actor_id = 0x10;
inline constexpr uint64_t primary_name = 0x18;
inline constexpr uint64_t secondary_name = 0x20;

template <typename ReadPointer, typename ReadByte, typename ReadString>
std::string read_props_name(uint64_t object, uint64_t expected_class,
                            uint8_t expected_actor, ReadPointer read_pointer,
                            ReadByte read_byte, ReadString read_string) {
    if (!object || !expected_class || expected_actor < 1 || expected_actor > 64) return {};
    if (read_pointer(object) != expected_class) return {};
    if (read_byte(object + actor_id) != expected_actor) return {};
    const std::string primary = read_string(read_pointer(object + primary_name));
    if (!primary.empty()) return primary;
    return read_string(read_pointer(object + secondary_name));
}
} // namespace nickname_profile
