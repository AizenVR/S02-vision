#pragma once

// Stable, read-only net-object list snapshot. Layout comes from the target
// adapter; this module does not assume a game version or global address.
#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <cstddef>
#include <cstdint>
#include <unordered_set>
#include <utility>
#include <vector>

namespace registry_snapshot_guard {

enum class Status { Valid, Empty, Unstable, Invalid };

struct Layout {
    uint64_t registry_store{}, store_objects{}, list_count{}, list_items{};
    uint64_t array_length{}, array_data{}, player_world{}, player_local{}, object_id{};
};

struct Actor {
    uint64_t object{}, world{};
    uint32_t id{};
    bool local{};
};

struct Snapshot {
    uint64_t registry{}, store{}, list{}, array{}, active_world{}, local_object{};
    int count{};
    std::vector<Actor> actors;
};

// S-style compact actor fields: read ID/world/local in a single bounded
// span after class verification. Do not batch over a 4 KiB boundary, and
// fall back to individual field reads if the remote allocation is fragmented.
// This is an optimization only; invalid/partial reads are never accepted.
template<class Read>
bool compact_actor_fields(Read&& read, uint64_t object, const Layout& f,
                          uint64_t& world, uint32_t& id, uint8_t& local) {
    if (f.player_world > 128 || f.object_id > 128 || f.player_local > 128)
        return false;
    const uint64_t first = std::min({f.player_world, f.object_id, f.player_local});
    const uint64_t last = std::max({f.player_world + sizeof(world),
                                    f.object_id + sizeof(id),
                                    f.player_local + sizeof(local)});
    if (last < first || last - first > 128 ||
        object > (std::numeric_limits<uint64_t>::max)() - last) return false;
    const uint64_t start = object + first;
    if ((start & 0xfff) + (last - first) > 0x1000) return false;
    std::array<uint8_t, 128> bytes{};
    if (!read(start, bytes.data(), static_cast<size_t>(last - first))) return false;
    std::memcpy(&world, bytes.data() + f.player_world - first, sizeof(world));
    std::memcpy(&id, bytes.data() + f.object_id - first, sizeof(id));
    std::memcpy(&local, bytes.data() + f.player_local - first, sizeof(local));
    return true;
}

// Read(addr, dst, size) returns true only for an exact successful read.
// Pointer(addr) validates the target's remote-address conventions.
// A moving list is Unstable (transient), not a broken registry (Invalid).
template<class Read, class Pointer>
Status capture(Read&& read, Pointer&& pointer, uint64_t candidate,
               uint64_t registry_class, uint64_t store_class,
               uint64_t player_class, const Layout& f, Snapshot& destination) {
    destination = {};
    auto value = [&](uint64_t address, auto& out) -> bool {
        return read(address, &out, sizeof(out));
    };
    if (!pointer(candidate) || !pointer(registry_class) ||
        !pointer(store_class) || !pointer(player_class)) return Status::Invalid;
    uint64_t klass{}, store{}, list{}, array{}, length{};
    int32_t count{};
    if (!value(candidate, klass) || klass != registry_class ||
        !value(candidate + f.registry_store, store) || !pointer(store) ||
        !value(store, klass) || klass != store_class ||
        !value(store + f.store_objects, list) || !pointer(list) ||
        !value(list + f.list_count, count) || count < 0 || count > 4096 ||
        !value(list + f.list_items, array)) return Status::Invalid;
    if (count && (!pointer(array) || !value(array + f.array_length, length) ||
                  length < static_cast<uint32_t>(count) || length > 8192)) return Status::Invalid;
    if (!count && array && !pointer(array)) return Status::Invalid;

    std::vector<uint64_t> slots(static_cast<size_t>(count), 0);
    if (count && !read(array + f.array_data, slots.data(), slots.size() * sizeof(uint64_t)))
        return Status::Unstable;

    Snapshot sample;
    sample.registry = candidate;
    sample.store = store;
    sample.list = list;
    sample.array = array;
    sample.count = count;
    sample.actors.reserve(std::min(static_cast<size_t>(count), size_t(32)));
    std::unordered_set<uint64_t> seen;
    for (uint64_t object : slots) {
        if (!pointer(object) || !seen.insert(object).second) continue;
        if (!value(object, klass)) return Status::Unstable;
        if (klass != player_class) continue;
        Actor actor;
        actor.object = object;
        uint8_t local{};
        if (!compact_actor_fields(read, object, f, actor.world, actor.id, local) &&
            (!value(object + f.player_world, actor.world) ||
             !value(object + f.object_id, actor.id) ||
             !value(object + f.player_local, local))) return Status::Unstable;
        if (!pointer(actor.world) || !actor.id || local > 1) continue;
        actor.local = local != 0;
        if (actor.local) {
            if (sample.local_object && sample.local_object != object) return Status::Unstable;
            sample.local_object = object;
            sample.active_world = actor.world;
        } else if (!sample.active_world) {
            sample.active_world = actor.world;
        }
        sample.actors.push_back(actor);
    }
    // Revalidate the mutable owner + header and re-read all list slots.
    // Comparison of count alone is insufficient: respawn can replace actors
    // in the same backing array without changing count or array pointer.
    uint64_t after_store{}, after_list{}, after_array{}, after_length{};
    int32_t after_count{};
    if (!value(candidate, klass) || klass != registry_class ||
        !value(candidate + f.registry_store, after_store) || after_store != store ||
        !value(store, klass) || klass != store_class ||
        !value(store + f.store_objects, after_list) || after_list != list ||
        !value(list + f.list_count, after_count) || after_count != count ||
        !value(list + f.list_items, after_array) || after_array != array)
        return Status::Unstable;
    if (count) {
        if (!value(array + f.array_length, after_length) || after_length != length)
            return Status::Unstable;
        std::vector<uint64_t> verify(slots.size(), 0);
        if (!read(array + f.array_data, verify.data(), verify.size() * sizeof(uint64_t)) ||
            verify != slots) return Status::Unstable;
    }
    // An actor may be recycled while the snapshot is constructed; its ID,
    // world and ownership must still match the values sampled above.
    for (const Actor& actor : sample.actors) {
        uint64_t current_class{}, current_world{};
        uint32_t current_id{};
        uint8_t current_local{};
        if (!value(actor.object, current_class) || current_class != player_class)
            return Status::Unstable;
        if (!compact_actor_fields(read, actor.object, f,
                                  current_world, current_id, current_local) &&
            (!value(actor.object + f.player_world, current_world) ||
             !value(actor.object + f.object_id, current_id) ||
             !value(actor.object + f.player_local, current_local)))
            return Status::Unstable;
        if (current_world != actor.world || current_id != actor.id ||
            current_local != static_cast<uint8_t>(actor.local)) return Status::Unstable;
    }
    destination = std::move(sample);
    return count == 0 ? Status::Empty : Status::Valid;
}
}  // namespace registry_snapshot_guard
