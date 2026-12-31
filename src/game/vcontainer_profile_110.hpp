#pragma once

// Curated read-only offsets from the operator's offsets.hpp and dump.cs.
// They are metadata candidates for Standoff2 1.1.0 ARM64, not proof that a
// matching object or service instance currently exists in the game process.
// No code or managed method RVA in this file may be called by the external AL1.

#include <cstdint>
#include "offsets_authoritative_110.hpp"

namespace vcontainer_profile_110 {
inline constexpr const char* kNativeSha256 =
    "ba0966976204fa3f7a2755c9588d32299fe7eb794b712c9f1a444e046cbe7c13";
inline constexpr std::uint64_t kSettingsTypeInfo = 0xCD2C490;
inline constexpr std::uint64_t kLifetimeScopeTypeInfo = 0xCD26530;
inline constexpr std::uint64_t kContainerTypeInfo = 0xCD20338;
inline constexpr std::uint64_t kScopedContainerTypeInfo = 0xCD29F08;
inline constexpr std::uint64_t kClientWorldTypeInfo = 0xCD2F9B0;
inline constexpr std::uint64_t kNetObjectManagerTypeInfo = 0xCD32028;
inline constexpr std::uint64_t kNetObjectRegistryTypeInfo = 0xCD303E8;
inline constexpr std::uint64_t kPlayerTypeInfo = 0xCD32658;

inline constexpr std::uint32_t kSettingsRootStatic = 0x8;
inline constexpr std::uint32_t kScopeContainer = 0x50;
inline constexpr std::uint32_t kScopeParent = 0x58;
inline constexpr std::uint32_t kClientWorldManager = 0x40;
inline constexpr std::uint32_t kManagerRegistry = 0x30;
inline constexpr std::uint32_t kRegistryObjects = 0x18;
inline constexpr std::uint32_t kContainerRegistry = 0x20;
inline constexpr std::uint32_t kScopedContainerRegistry = 0x30;
inline constexpr std::uint32_t kRegistrationImplementationType = 0x10;
inline constexpr std::uint32_t kRegistrationProvider = 0x28;
inline constexpr std::uint32_t kExistingInstanceProviderInstance = 0x10;

inline constexpr std::uint32_t kClassStaticFields =
    static_cast<std::uint32_t>(astra::offsets::class_layout::kStaticFields);
inline constexpr std::uint32_t kClassName =
    static_cast<std::uint32_t>(astra::offsets::class_layout::kName);
inline constexpr std::uint32_t kClassNamespaceHint =
    static_cast<std::uint32_t>(astra::offsets::class_layout::kNamespace);
inline constexpr std::uint32_t kClassParent =
    static_cast<std::uint32_t>(astra::offsets::class_layout::kParent);

// Cross-check the TypeInfo slots that both AL1 and the new reference share.
static_assert(kClientWorldTypeInfo == astra::offsets::typeinfo::kClientWorld);
static_assert(kNetObjectManagerTypeInfo == astra::offsets::typeinfo::kRegistry);
static_assert(kNetObjectRegistryTypeInfo == astra::offsets::typeinfo::kStore);
static_assert(kPlayerTypeInfo == astra::offsets::typeinfo::kPlayer);
} // namespace vcontainer_profile_110
