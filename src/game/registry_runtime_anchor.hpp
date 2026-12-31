#pragma once

// External-only, read-only, runtime-verified world -> registry shortcut.
// Never infer this relation from a dump or TypeInfo slot alone. The anchor
// is armed only after a live registry is validated in both directions.

#include <cstddef>
#include <cstdint>
#include <limits>

namespace registry_runtime_anchor {

struct Session {
    int pid{-1};
    std::uint64_t base{};
    std::uint64_t epoch{};
    bool operator==(const Session& other) const {
        return pid == other.pid && base == other.base && epoch == other.epoch;
    }
    bool valid() const { return pid > 0 && base != 0 && epoch != 0; }
};

struct Layout {
    std::uint32_t registry_world{};
    std::uint32_t world_registry{};
    bool valid() const {
        return registry_world >= sizeof(std::uint64_t) &&
               world_registry >= sizeof(std::uint64_t) &&
               registry_world < 0x4000 && world_registry < 0x4000;
    }
};

enum class Status : std::uint8_t {
    NoAnchor, SessionChanged, MissingClass, ReadFailed, InvalidWorld,
    InvalidRegistry, ChangedDuringRead, Resolved
};

inline const char* status_name(Status s) {
    switch (s) {
        case Status::NoAnchor: return "no_anchor";
        case Status::SessionChanged: return "session_changed";
        case Status::MissingClass: return "missing_class";
        case Status::ReadFailed: return "read_failed";
        case Status::InvalidWorld: return "invalid_world";
        case Status::InvalidRegistry: return "invalid_registry";
        case Status::ChangedDuringRead: return "changed_during_read";
        case Status::Resolved: return "resolved";
    }
    return "unknown";
}

struct Result {
    Status status{Status::NoAnchor};
    std::uint64_t registry{};
};

class Resolver {
    Session session_{};
    Layout layout_{};
    std::uint64_t world_{};
    std::uint64_t world_class_{};
    std::uint64_t last_registry_{};
    bool armed_{};

    template<class Reader, class Pointer>
    static bool read_pointer(std::uint64_t object, std::uint32_t offset,
                             Reader&& read, Pointer&& pointer, std::uint64_t& value) {
        value = 0;
        return pointer(object) &&
               object <= (std::numeric_limits<std::uint64_t>::max)() - offset &&
               read(object + offset, &value, sizeof(value));
    }

public:
    void reset() {
        armed_ = false;
        session_ = {};
        layout_ = {};
        world_ = world_class_ = last_registry_ = 0;
    }
    bool armed() const { return armed_; }
    std::uint64_t world() const { return world_; }
    std::uint64_t last_registry() const { return last_registry_; }

    // Called only after the fallback or another evidence-gated path has
    // confirmed a registry. A matching IL2CPP class is checked at both ends.
    template<class Reader, class Pointer, class Validate>
    bool observe(const Session& session, const Layout& layout,
                 std::uint64_t registry, std::uint64_t registry_class,
                 std::uint64_t world_class, Reader&& read,
                 Pointer&& pointer, Validate&& validate) {
        if (!(session == session_)) reset();
        if (!session.valid() || !layout.valid() || !pointer(registry) ||
            !pointer(registry_class) || !pointer(world_class) ||
            !validate(registry)) return false;
        std::uint64_t found_registry_class{}, world{}, found_world_class{};
        std::uint64_t reverse{}, stable_world{}, stable_reverse{};
        if (!read_pointer(registry, 0, read, pointer, found_registry_class) ||
            found_registry_class != registry_class ||
            !read_pointer(registry, layout.registry_world, read, pointer, world) ||
            !pointer(world) ||
            !read_pointer(world, 0, read, pointer, found_world_class) ||
            found_world_class != world_class ||
            !read_pointer(world, layout.world_registry, read, pointer, reverse) ||
            reverse != registry ||
            !read_pointer(registry, layout.registry_world, read, pointer, stable_world) ||
            !read_pointer(world, layout.world_registry, read, pointer, stable_reverse) ||
            stable_world != world || stable_reverse != registry)
            return false;
        session_ = session;
        layout_ = layout;
        world_ = world;
        world_class_ = world_class;
        last_registry_ = registry;
        armed_ = true;
        return true;
    }

    // O(1) recovery after respawn when the already observed world remains
    // alive and its registry pointer changes. Every lookup revalidates.
    template<class Reader, class Pointer, class Validate>
    Result resolve(const Session& session, std::uint64_t registry_class,
                   std::uint64_t world_class, Reader&& read,
                   Pointer&& pointer, Validate&& validate) {
        if (!armed_) return {};
        if (!(session == session_) || !session.valid()) {
            reset();
            return {Status::SessionChanged, 0};
        }
        if (!pointer(registry_class) || !pointer(world_class))
            return {Status::MissingClass, 0};
        if (world_class != world_class_)
            return {Status::InvalidWorld, 0};
        std::uint64_t actual_world_class{};
        if (!read_pointer(world_, 0, read, pointer, actual_world_class))
            return {Status::ReadFailed, 0};
        if (actual_world_class != world_class_)
            return {Status::InvalidWorld, 0};
        std::uint64_t registry{}, actual_registry_class{}, reverse_world{};
        if (!read_pointer(world_, layout_.world_registry, read, pointer, registry) ||
            !pointer(registry))
            return {Status::ReadFailed, 0};
        if (!read_pointer(registry, 0, read, pointer, actual_registry_class) ||
            actual_registry_class != registry_class ||
            !read_pointer(registry, layout_.registry_world, read, pointer, reverse_world) ||
            reverse_world != world_ || !validate(registry))
            return {Status::InvalidRegistry, 0};
        std::uint64_t after{};
        if (!read_pointer(world_, layout_.world_registry, read, pointer, after) ||
            after != registry) return {Status::ChangedDuringRead, 0};
        last_registry_ = registry;
        return {Status::Resolved, registry};
    }
};

} // namespace registry_runtime_anchor
