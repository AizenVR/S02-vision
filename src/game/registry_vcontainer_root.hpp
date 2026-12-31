#pragma once

// Read-only VContainer bootstrap inspection. This is NOT a registry resolver.
// A valid root Container does not establish a path to the active ClientWorld.
// All remote pointers are checked before dereference and never cached here.

#include <cstdint>
#include <limits>
#include <string>
#include "il2cpp_meta.hpp"
#include "vcontainer_profile_110.hpp"

namespace registry_vcontainer_root {

enum class Status : std::uint8_t {
    NoLibrary, PendingTypeInfo, UnreadableTypeInfo, InvalidTypeInfo,
    TypeIdentityMismatch, UnreadableClassIdentity, MissingStaticFields, NoRootScope,
    InvalidRootScope, NoContainer, InvalidContainer,
    ChangedDuringRead, RootReady
};
inline const char* status_name(Status status) {
    switch (status) {
        case Status::NoLibrary: return "no_library";
        case Status::PendingTypeInfo: return "pending_typeinfo";
        case Status::UnreadableTypeInfo: return "unreadable_typeinfo";
        case Status::InvalidTypeInfo: return "invalid_typeinfo";
        case Status::TypeIdentityMismatch: return "type_identity_mismatch";
        case Status::UnreadableClassIdentity: return "unreadable_class_identity";
        case Status::MissingStaticFields: return "missing_static_fields";
        case Status::NoRootScope: return "no_root_scope";
        case Status::InvalidRootScope: return "invalid_root_scope";
        case Status::NoContainer: return "no_container";
        case Status::InvalidContainer: return "invalid_container";
        case Status::ChangedDuringRead: return "changed_during_read";
        case Status::RootReady: return "root_ready";
    }
    return "unknown";
}

enum class Stage : std::uint8_t {
    Library, SettingsSlot, SettingsName, StaticFields, RootPointer,
    ScopeSlot, ScopeName, ScopeInheritance, ContainerPointer,
    ContainerClass, ContainerSlot, Stability, Complete
};
inline const char* stage_name(Stage stage) {
    switch (stage) {
        case Stage::Library: return "library";
        case Stage::SettingsSlot: return "settings_slot";
        case Stage::SettingsName: return "settings_name";
        case Stage::StaticFields: return "static_fields";
        case Stage::RootPointer: return "root_pointer";
        case Stage::ScopeSlot: return "scope_slot";
        case Stage::ScopeName: return "scope_name";
        case Stage::ScopeInheritance: return "scope_inheritance";
        case Stage::ContainerPointer: return "container_pointer";
        case Stage::ContainerClass: return "container_class";
        case Stage::ContainerSlot: return "container_slot";
        case Stage::Stability: return "stability";
        case Stage::Complete: return "complete";
    }
    return "unknown";
}
inline const char* slot_name(astra::il2cpp_meta::SlotState state) {
    using astra::il2cpp_meta::SlotState;
    switch (state) {
        case SlotState::Unreadable: return "unreadable";
        case SlotState::Pending: return "pending";
        case SlotState::Resolved: return "resolved";
        case SlotState::Invalid: return "invalid";
    }
    return "unknown";
}

struct Result {
    Status status{Status::NoLibrary};
    std::uint64_t root_scope{};
    std::uint64_t root_container{};
    Stage stage{Stage::Library};
    astra::il2cpp_meta::Slot settings{};
    astra::il2cpp_meta::Slot lifetime{};
    astra::il2cpp_meta::Slot standard_container{};
    astra::il2cpp_meta::Slot scoped_container{};
    std::string observed_name{};
    // Class-name layouts documented in the supplied AL1: current profile
    // (+0x188) and the earlier runtime-validated IL2CPP table (+0x198).
    // A layout is selected ONLY after an exact VContainerSettings match.
    std::uint32_t verified_name_offset{};
    std::uint64_t name_ptr_primary{};
    std::uint64_t name_ptr_legacy{};
};

template<class Reader, class Pointer>
Result inspect(std::uint64_t library_base, Reader&& read, Pointer&& pointer) {
    using namespace vcontainer_profile_110;
    using astra::il2cpp_meta::SlotState;
    Result result{};
    auto finish = [&](Status status, Stage stage) {
        result.status = status;
        result.stage = stage;
        return result;
    };
    if (!pointer(library_base)) return result;
    auto get = [&](std::uint64_t object, std::uint32_t offset, std::uint64_t& out) {
        out = 0;
        return pointer(object) &&
               object <= (std::numeric_limits<std::uint64_t>::max)() - offset &&
               read(object + offset, &out, sizeof(out));
    };
    auto slot = [&](std::uint64_t rva) {
        return astra::il2cpp_meta::typeinfo_slot(library_base, rva, read);
    };
    auto classify = [](SlotState state) {
        switch (state) {
            case SlotState::Pending: return Status::PendingTypeInfo;
            case SlotState::Unreadable: return Status::UnreadableTypeInfo;
            case SlotState::Invalid: return Status::InvalidTypeInfo;
            case SlotState::Resolved: break;
        }
        return Status::RootReady;
    };
    // The 1.0.150 log resolves the VContainerSettings TypeInfo slot but
    // fails while reading its name. The AL1 source itself documents two
    // layouts: +0x188 (supplied offsets) and +0x198 (previously observed in
    // the running IL2CPP runtime). Neither address is trusted without an
    // exact expected class name; no heap or memory-region search occurs.
    constexpr std::uint32_t kLegacyNameOffset = 0x198;
    auto has_name = [&](std::uint64_t klass, const char* expected) {
        const std::uint32_t choices[] = {kClassName, kLegacyNameOffset};
        std::string first_readable;
        for (const auto offset : choices) {
            // Once VContainerSettings selects a layout, require all later
            // class identities to use that same layout in this inspection.
            if (result.verified_name_offset && offset != result.verified_name_offset)
                continue;
            if (offset == kLegacyNameOffset && kClassName == kLegacyNameOffset)
                continue;
            astra::il2cpp_meta::Identity identity{};
            if (!astra::il2cpp_meta::class_identity(
                    klass, offset, kClassNamespaceHint, read, identity)) continue;
            if (first_readable.empty()) first_readable = identity.name;
            if (identity.name == expected) {
                if (!result.verified_name_offset) result.verified_name_offset = offset;
                result.observed_name = identity.name;
                return true;
            }
        }
        result.observed_name = first_readable.empty() ? "<unreadable>" : first_readable;
        return false;
    };
    result.settings = slot(kSettingsTypeInfo);
    if (result.settings.state != SlotState::Resolved)
        return finish(classify(result.settings.state), Stage::SettingsSlot);
    // Raw name pointers make failures diagnosable without guessing from the
    // single generic unreadable_class_identity status.
    get(result.settings.klass, kClassName, result.name_ptr_primary);
    get(result.settings.klass, kLegacyNameOffset, result.name_ptr_legacy);
    if (!has_name(result.settings.klass, "VContainerSettings"))
        return finish(result.observed_name == "<unreadable>"
                          ? Status::UnreadableClassIdentity
                          : Status::TypeIdentityMismatch, Stage::SettingsName);

    std::uint64_t static_fields{}, root{};
    if (!get(result.settings.klass, kClassStaticFields, static_fields) ||
        !pointer(static_fields))
        return finish(Status::MissingStaticFields, Stage::StaticFields);
    if (!get(static_fields, kSettingsRootStatic, root) || !pointer(root))
        return finish(Status::NoRootScope, Stage::RootPointer);
    result.root_scope = root;

    // Inspect the root before requiring a second TypeInfo slot. LifetimeScope
    // can remain uninitialized even when the concrete root already exists.
    std::uint64_t actual_scope{};
    if (!get(root, 0, actual_scope) || !pointer(actual_scope))
        return finish(Status::InvalidRootScope, Stage::ScopeInheritance);
    result.lifetime = slot(kLifetimeScopeTypeInfo);
    if (result.lifetime.state != SlotState::Resolved)
        return finish(classify(result.lifetime.state), Stage::ScopeSlot);
    if (!has_name(result.lifetime.klass, "LifetimeScope"))
        return finish(result.observed_name == "<unreadable>"
                          ? Status::UnreadableClassIdentity
                          : Status::TypeIdentityMismatch, Stage::ScopeName);

    bool inherits_scope = false;
    for (int depth = 0; depth < 16 && pointer(actual_scope); ++depth) {
        if (actual_scope == result.lifetime.klass) {
            inherits_scope = true;
            break;
        }
        std::uint64_t parent{};
        if (!get(actual_scope, kClassParent, parent) ||
            !pointer(parent) || parent == actual_scope) break;
        actual_scope = parent;
    }
    if (!inherits_scope)
        return finish(Status::InvalidRootScope, Stage::ScopeInheritance);

    std::uint64_t container{}, container_class{};
    if (!get(root, kScopeContainer, container) || !pointer(container))
        return finish(Status::NoContainer, Stage::ContainerPointer);
    result.root_container = container;
    if (!get(container, 0, container_class) || !pointer(container_class))
        return finish(Status::InvalidContainer, Stage::ContainerClass);

    result.standard_container = slot(kContainerTypeInfo);
    result.scoped_container = slot(kScopedContainerTypeInfo);
    // A missing UNUSED container variant must not block a matched class.
    // Only require the actual variant's TypeInfo to be resolved and named.
    const bool standard_match = result.standard_container.state == SlotState::Resolved &&
                                result.standard_container.klass == container_class;
    const bool scoped_match = result.scoped_container.state == SlotState::Resolved &&
                              result.scoped_container.klass == container_class;
    if (!standard_match && !scoped_match) {
        if (result.standard_container.state == SlotState::Pending ||
            result.scoped_container.state == SlotState::Pending)
            return finish(Status::PendingTypeInfo, Stage::ContainerSlot);
        if (result.standard_container.state == SlotState::Unreadable ||
            result.scoped_container.state == SlotState::Unreadable)
            return finish(Status::UnreadableTypeInfo, Stage::ContainerSlot);
        return finish(Status::InvalidContainer, Stage::ContainerClass);
    }
    if (!has_name(container_class, standard_match ? "Container" : "ScopedContainer"))
        return finish(result.observed_name == "<unreadable>"
                          ? Status::UnreadableClassIdentity
                          : Status::TypeIdentityMismatch, Stage::ContainerClass);

    std::uint64_t after_root{}, after_container{};
    if (!get(static_fields, kSettingsRootStatic, after_root) ||
        !get(root, kScopeContainer, after_container) ||
        after_root != root || after_container != container)
        return finish(Status::ChangedDuringRead, Stage::Stability);
    result.observed_name.clear();
    return finish(Status::RootReady, Stage::Complete);
}

} // namespace registry_vcontainer_root
