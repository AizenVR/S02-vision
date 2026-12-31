#pragma once

// Bounded, consistent player-slot window for registry recovery. This is a
// read-only snapshot of the existing AL1 list layout, not a new resolver.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace registry_roster_window {

enum class Status : uint8_t { Valid, Empty, Invalid, Unstable };

struct Layout {
    uint64_t registry_store{}, store_objects{}, list_count{}, list_items{};
    uint64_t array_length{}, array_data{};
};

template<class Reader, class Pointer>
Status capture(Reader&& read, Pointer&& pointer,
               uint64_t registry, const Layout& fields,
               size_t cap, std::vector<uint64_t>& slots,
               size_t* total_count = nullptr) {
    slots.clear();
    if (total_count) *total_count = 0;
    if (!pointer(registry) || cap == 0 || cap > 128) return Status::Invalid;
    auto get = [&](uint64_t base, uint64_t offset, auto& value) -> bool {
        if (!pointer(base) || offset > (std::numeric_limits<uint64_t>::max)() - base)
            return false;
        return read(base + offset, &value, sizeof(value));
    };
    uint64_t store{}, list{}, array{}, length{};
    int32_t count{};
    if (!get(registry, fields.registry_store, store) ||
        !get(store, fields.store_objects, list) ||
        !get(list, fields.list_count, count) || count < 0 || count > 4096 ||
        !get(list, fields.list_items, array)) return Status::Invalid;
    if (count == 0) return Status::Empty;
    if (!pointer(array) || !get(array, fields.array_length, length) ||
        length < static_cast<uint32_t>(count) || length > 8192)
        return Status::Invalid;
    const size_t size = std::min(static_cast<size_t>(count), cap);
    if (fields.array_data > (std::numeric_limits<uint64_t>::max)() - array ||
        size > ((std::numeric_limits<uint64_t>::max)() - array - fields.array_data) / 8)
        return Status::Invalid;
    std::vector<uint64_t> sampled(size);
    if (!read(array + fields.array_data, sampled.data(), size * sizeof(uint64_t)))
        return Status::Unstable;
    int32_t after_count{};
    uint64_t after_array{}, after_store{}, after_list{};
    if (!get(registry, fields.registry_store, after_store) || after_store != store ||
        !get(store, fields.store_objects, after_list) || after_list != list ||
        !get(list, fields.list_count, after_count) || after_count != count ||
        !get(list, fields.list_items, after_array) || after_array != array)
        return Status::Unstable;
    // A spawn can replace a list entry without changing owner, count, or
    // array identity. Match S's independent second slot sample.
    std::vector<uint64_t> verified(size);
    if (!read(array + fields.array_data, verified.data(), size * sizeof(uint64_t)) ||
        verified != sampled) return Status::Unstable;
    slots = std::move(sampled);
    if (total_count) *total_count = static_cast<size_t>(count);
    return Status::Valid;
}

} // namespace registry_roster_window
