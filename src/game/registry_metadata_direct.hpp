#pragma once

// Read-only, evidence-gated shortcut from a verified IL2CPP static reference
// to the game's registry. All pointers are remote; no target code is invoked.
// A TypeInfo address by itself is NOT an instance address.

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include "il2cpp_meta.hpp"

namespace registry_metadata_direct {

enum class Status : uint8_t {
    NoVerifiedPath, PendingMetadata, InvalidMetadata, MissingRoot,
    Unstable, InvalidRegistry, Resolved
};

inline const char* status_name(Status s) {
    switch (s) {
        case Status::NoVerifiedPath: return "no_verified_path";
        case Status::PendingMetadata: return "pending_metadata";
        case Status::InvalidMetadata: return "invalid_metadata";
        case Status::MissingRoot: return "missing_root";
        case Status::Unstable: return "unstable";
        case Status::InvalidRegistry: return "invalid_registry";
        case Status::Resolved: return "resolved";
    }
    return "unknown";
}

struct Hop {
    // Field offset on an object whose class matches owner_typeinfo_rva.
    uint64_t owner_typeinfo_rva{};
    const char* owner_name{};
    const char* owner_namespace{};
    uint32_t field_offset{};
};

struct Path {
    // Set verified=true only when all roots, owner types, offsets and the
    // libunity build identity are checked against the SAME target build.
    bool verified{};
    uint64_t static_owner_typeinfo_rva{};
    const char* static_owner_name{};
    const char* static_owner_namespace{};
    uint32_t class_name_offset{};
    uint32_t class_namespace_offset{};
    uint32_t class_parent_offset{}; // Optional: enables validated derived IL2CPP types.
    uint32_t class_static_fields_offset{};
    uint32_t static_root_offset{};
    std::array<Hop, 4> hops{};
    uint8_t hop_count{};
};

struct Result {
    Status status{Status::NoVerifiedPath};
    uint64_t registry{};
};

inline bool valid_path(const Path& p) {
    if (!p.verified || !p.static_owner_typeinfo_rva ||
        !p.static_owner_name || !*p.static_owner_name ||
        !p.static_owner_namespace || !p.class_name_offset ||
        !p.class_namespace_offset || !p.class_static_fields_offset ||
        p.class_name_offset > 0x800 || p.class_namespace_offset > 0x800 ||
        p.class_static_fields_offset > 0x800 || p.class_parent_offset > 0x800 ||
        p.static_root_offset > 0x4000 ||
        p.hop_count > p.hops.size()) return false;
    for (size_t i = 0; i < p.hop_count; ++i) {
        const Hop& h = p.hops[i];
        if (!h.owner_typeinfo_rva || !h.owner_name || !*h.owner_name ||
            !h.owner_namespace || h.field_offset > 0x4000) return false;
    }
    return true;
}

template <typename Reader, typename Pointer, typename Validate>
Result resolve(uint64_t library_base, const Path& path,
               Reader&& read, Pointer&& pointer, Validate&& validate) {
    if (!valid_path(path)) return {};
    if (!pointer(library_base)) return {Status::InvalidMetadata, 0};
    auto read_ptr = [&](uint64_t base, uint64_t offset, uint64_t& value) {
        value = 0;
        return pointer(base) &&
               offset <= (std::numeric_limits<uint64_t>::max)() - base &&
               read(base + offset, &value, sizeof(value));
    };
    auto check_class = [&](uint64_t klass, const char* expected_name,
                           const char* expected_namespace) {
        (void)expected_namespace;
        astra::il2cpp_meta::Identity id{};
        return astra::il2cpp_meta::class_identity(klass,
            path.class_name_offset, path.class_namespace_offset, read, id) &&
            id.name == expected_name; // namespace_hint is an image-table hint, not class namespace.
    };
    auto class_is_a = [&](uint64_t actual, uint64_t expected) {
        // Bounded parent walk; both classes come from the same target session.
        for (uint32_t depth = 0; depth < 16 && pointer(actual); ++depth) {
            if (actual == expected) return true;
            if (!path.class_parent_offset) return false;
            uint64_t parent{};
            if (!read_ptr(actual, path.class_parent_offset, parent) ||
                !pointer(parent) || parent == actual) return false;
            actual = parent;
        }
        return false;
    };
    auto klass_from_slot = [&](uint64_t rva) {
        return astra::il2cpp_meta::typeinfo_slot(library_base, rva, read);
    };
    const auto owner = klass_from_slot(path.static_owner_typeinfo_rva);
    if (owner.state == astra::il2cpp_meta::SlotState::Pending ||
        owner.state == astra::il2cpp_meta::SlotState::Unreadable)
        return {Status::PendingMetadata, 0};
    if (owner.state != astra::il2cpp_meta::SlotState::Resolved ||
        !check_class(owner.klass, path.static_owner_name, path.static_owner_namespace))
        return {Status::InvalidMetadata, 0};

    uint64_t static_fields{}, root{};
    if (!read_ptr(owner.klass, path.class_static_fields_offset, static_fields) ||
        !read_ptr(static_fields, path.static_root_offset, root) || !pointer(root))
        return {Status::MissingRoot, 0};
    uint64_t candidate = root;
    for (size_t i = 0; i < path.hop_count; ++i) {
        const Hop& hop = path.hops[i];
        const auto expected = klass_from_slot(hop.owner_typeinfo_rva);
        if (expected.state == astra::il2cpp_meta::SlotState::Unreadable ||
            expected.state == astra::il2cpp_meta::SlotState::Pending)
            return {Status::PendingMetadata, 0};
        if (expected.state != astra::il2cpp_meta::SlotState::Resolved ||
            !check_class(expected.klass, hop.owner_name, hop.owner_namespace))
            return {Status::InvalidMetadata, 0};
        uint64_t actual{}, next{};
        if (!read_ptr(candidate, 0, actual) ||
            !class_is_a(actual, expected.klass))
            return {Status::InvalidMetadata, 0};
        if (!read_ptr(candidate, hop.field_offset, next) || !pointer(next))
            return {Status::MissingRoot, 0};
        candidate = next;
    }
    if (!validate(candidate)) return {Status::InvalidRegistry, 0};
    // Check that the static root did not change while traversing its chain.
    uint64_t after_root{};
    if (!read_ptr(static_fields, path.static_root_offset, after_root) || after_root != root)
        return {Status::Unstable, 0};
    return {Status::Resolved, candidate};
}

// FILL: Obtain the game-matched IL2CPP binary and metadata, resolve the
// static owner TypeInfo and prove every hop to the active player registry.
// Confirm the chain across scene reload and a fresh process before setting
// Path::verified. No direct path is available in the supplied evidence.
// The new supplied offsets.hpp provides VContainerSettings_TypeInfo 0xCD2C490,
// rootLifetimeScopeInstance static +0x8 and LifetimeScope.Container +0x50.
// The separate registry_vcontainer_root.hpp validates these bootstrap links.
// No verified path from the scope's Container to the active ClientWorld is
// supplied; keep this registry path disabled until the provider is validated.
inline constexpr Path kTargetPath{};

}  // namespace registry_metadata_direct
