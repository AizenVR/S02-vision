#pragma once
#include <cstdint>

// Offset-only representation of the spectator roster observed in the dump.
// SpectateTeamPlayerInfo is a value type stored inline inside List<T> array.
namespace nickname_roster {
inline constexpr uint64_t list_items = 0x10;
inline constexpr uint64_t list_count = 0x18;
inline constexpr uint64_t array_length = 0x18;
inline constexpr uint64_t array_data = 0x20;
inline constexpr uint64_t row_stride = 0x68;
inline constexpr uint64_t row_id = 0x00;
inline constexpr uint64_t row_props = 0x10;

template <typename ReadPointer, typename ReadInt, typename Accept>
unsigned inspect(uint64_t list, ReadPointer ptr, ReadInt integer, Accept accept) {
    if (!list) return 0;
    const int count = integer(list + list_count);
    const uint64_t array = ptr(list + list_items);
    if (count <= 0 || count > 16 || !array) return 0;
    const uint64_t length = ptr(array + array_length);
    if (length < static_cast<uint64_t>(count) || length > 32) return 0;
    unsigned matches = 0;
    for (int i = 0; i < count; ++i) {
        const uint64_t row = array + array_data + uint64_t(i) * row_stride;
        const int row_id_value = integer(row + row_id);
        if (row_id_value <= 0) continue;
        const uint64_t props = ptr(row + row_props);
        if (!props) continue;
        accept(row_id_value, props);
        ++matches;
    }
    return matches;
}
}
