#pragma once

// Read-only source catalog. The remap file and the string-literal export are
// reference material, not evidence that a foreign RVA is safe to dereference.
#include "offsets_authoritative_110.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace source_catalog110 {

struct WeaponAlias {
    std::string_view dump_label;
    std::string_view display_label;
};

// Names supplied by remap_final/offsets_remap.json. All 18 already have slots
// in weapon_names::fields; only the two spaced labels need normalization.
inline constexpr std::array<std::string_view, 18> kRemapWeaponNames = {{
    "ExplosiveMine", "PlayerTurret", "Explosion", "StunMine", "ReturnMark",
    "Electricity", "Fire", "TeleportGrenade", "ClownGrenade", "BuffGrenade",
    "StunMineGrenade", "Cleaver", "DeagleClown", "EventSPAS", "GhostHands",
    "PudgeExplosion", "GhostCloneExplosion", "Chandelier"
}};
inline constexpr std::array<WeaponAlias, 2> kDisplayAliases = {{
    {"DeagleClown", "Deagle Clown"},
    {"EventSPAS", "Event SPAS"}
}};

inline constexpr std::string_view normalize_weapon_name(std::string_view name) {
    for (const auto& alias : kDisplayAliases) {
        if (name == alias.dump_label) return alias.display_label;
    }
    return name;
}

// Keep stable C strings in the existing weapon ID map; do not allocate in the
// live reader. The input label is expected to have static storage duration.
inline const char* normalize_weapon_name(const char* name) {
    if (!name) return nullptr;
    const std::string_view value(name);
    if (value == "DeagleClown") return "Deagle Clown";
    if (value == "EventSPAS") return "Event SPAS";
    return name;
}

struct LiteralLabel {
    std::string_view text;
    std::string_view domain;
};

// Exact strings present in the supplied stringliteral.json export. Their
// addresses are intentionally NOT loaded: this file has no verified binding
// to the running executable or stable string-literal RVA semantics.
inline constexpr std::array<LiteralLabel, 10> kDiagnosticLabels = {{
    {"MainCamera", "camera"},
    {"MainCameraTransform", "camera"},
    {"SpectatorCamera", "camera"},
    {"NetObject.Id", "entity"},
    {"@netObjectId", "entity"},
    {"@weaponId", "weapon"},
    {"playerTransform.position", "transform"},
    {"TransformSnapshot", "transform"},
    {"Visibility", "visibility"},
    {"Collider", "geometry"}
}};

inline constexpr std::string_view diagnostic_domain(std::string_view literal) {
    for (const auto& entry : kDiagnosticLabels) {
        if (entry.text == literal) return entry.domain;
    }
    return {};
}

// Same Build-ID is not enough to resolve conflicting TypeInfo labels.
// Reference candidates are recorded for diagnostics only, never used by
// memory accessors. The VISION values remain authoritative.
inline constexpr std::string_view kRemapBuildId = "69815f2befe135c2";
inline constexpr std::string_view kRemapLibUnitySha256 =
    "ba0966976204fa3f7a2755c9588d32299fe7eb794b712c9f1a444e046cbe7c13";

struct RemapConflict {
    std::string_view name;
    std::uintptr_t reference_rva;
    std::uintptr_t vision_rva;
};
inline constexpr std::array<RemapConflict, 2> kConflicts = {{
    {"ClientWorld", 0xCD34DC8u, astra::offsets::typeinfo::kClientWorld},
    {"GrenadeCim", 0xCD2EDA8u, astra::offsets::typeinfo::kGrenadeCim}
}};

inline constexpr bool matching_build_identity() {
    return kRemapBuildId == astra::offsets::kLibUnityBuildId &&
           kRemapLibUnitySha256 == astra::offsets::kLibUnitySha256;
}
inline constexpr bool conflicts_are_unresolved() {
    for (const auto& entry : kConflicts) {
        if (entry.reference_rva == entry.vision_rva) return false;
    }
    return true;
}

static_assert(matching_build_identity(), "remap identity changed: review source catalog");
static_assert(conflicts_are_unresolved(), "remap offsets changed: revalidate conflicts");
static_assert(astra::offsets::typeinfo::kPlayer == 0xCD32658u);
static_assert(astra::offsets::typeinfo::kNetObject == 0xCD359A0u);
static_assert(astra::offsets::typeinfo::kRegistry == 0xCD32028u);
static_assert(astra::offsets::typeinfo::kStore == 0xCD303E8u);
static_assert(astra::offsets::typeinfo::kActor == 0xCD34C50u);
static_assert(astra::offsets::typeinfo::kStats == 0xCD360F0u);
static_assert(astra::offsets::typeinfo::kCharacterBindings == 0xCD1FA60u);
static_assert(astra::offsets::typeinfo::kBonesDictionary == 0xCD1F430u);
static_assert(astra::offsets::managed_rva::kPlayerGetPosition == 0x9C9B170u);
static_assert(astra::offsets::managed_rva::kWeaponGetId == 0x9CB3480u);
static_assert(astra::offsets::field::uyg::kActiveWeapon == 0x80u);

} // namespace source_catalog110
