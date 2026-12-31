#pragma once

// Bounded component discovery for an externally sampled object. Pointer
// identities and offsets are supplied by the caller; incomplete array reads
// cannot be interpreted as valid data.
#include <array>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace component_array_lookup {
struct Layout {
    std::uint64_t container_first = 0x10;
    std::uint64_t container_last = 0x38;
    std::uint64_t array_length = 0x18;
    std::uint64_t array_data = 0x20;
};
inline constexpr std::size_t kMaxComponents = 256;

template<class Reader, class ValidPointer, class Matches>
std::uint64_t find(std::uint64_t container, const Layout& layout,
                   Reader&& read, ValidPointer&& valid_pointer,
                   Matches&& matches) {
    if (!valid_pointer(container) || layout.container_first > layout.container_last ||
        layout.container_last > 0x1000 ||
        (layout.container_first & 7u) || (layout.container_last & 7u)) return 0;
    std::array<std::uint64_t, kMaxComponents> entries{};
    for (std::uint64_t field = layout.container_first;
         field <= layout.container_last; field += sizeof(std::uint64_t)) {
        if (container > (std::numeric_limits<std::uint64_t>::max)() - field) return 0;
        std::uint64_t array = 0;
        if (!read(container + field, &array, sizeof(array)) || !valid_pointer(array)) continue;
        if (array > (std::numeric_limits<std::uint64_t>::max)() - layout.array_length ||
            array > (std::numeric_limits<std::uint64_t>::max)() - layout.array_data) continue;
        std::uint64_t count = 0;
        if (!read(array + layout.array_length, &count, sizeof(count)) ||
            count == 0 || count > entries.size()) continue;
        const std::uint64_t first = array + layout.array_data;
        if (first > (std::numeric_limits<std::uint64_t>::max)() - count * sizeof(std::uint64_t))
            continue;
        // Read in contiguous, page-bounded slices. A full array can straddle
        // an unmapped page after a respawn; previously visible components in
        // earlier readable pages remain discoverable without single-word I/O.
        for (std::size_t index = 0; index < count;) {
            const std::uint64_t address = first + index * sizeof(std::uint64_t);
            const std::size_t page_room = std::size_t((4096u - (address & 4095u)) / 8u);
            if (!page_room) break;
            const std::size_t batch = std::min(std::size_t(count) - index, page_room);
            entries.fill(0);
            const bool full_batch = read(address, entries.data(), batch * sizeof(std::uint64_t));
            // If the first word is inaccessible, fail closed for this page.
            // Otherwise recover readable entries following a partial bulk failure.
            if (!full_batch && !read(address, entries.data(), sizeof(std::uint64_t))) break;
            for (std::size_t i = 0; i < batch; ++i) {
                std::uint64_t value = full_batch || i == 0 ? entries[i] : 0;
                if (!full_batch && i != 0 &&
                    !read(address + i * sizeof(std::uint64_t), &value, sizeof(value))) continue;
                if (!valid_pointer(value) || !matches(value)) continue;
                std::uint64_t current_array = 0, current_count = 0;
                if (!read(container + field, &current_array, sizeof(current_array)) ||
                    current_array != array ||
                    !read(array + layout.array_length, &current_count, sizeof(current_count)) ||
                    current_count != count) continue;
                return value;
            }
            index += batch;
        }
    }
    return 0;
}
} // namespace component_array_lookup
