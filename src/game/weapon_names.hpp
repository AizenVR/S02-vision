// Weapon names from the provided Standoff 2 1.1.0 ARM64 offsets.hpp.
// IMPORTANT: s_* values in c20273_WeaponIds are STATIC FIELD OFFSETS,
// not weapon IDs. IDs are read from the game's initialized static fields.
// A failed or ambiguous read never creates guessed names.
#pragma once
#include "game.hpp"
#include "source_catalog_110.hpp"
#include <array>
#include <unordered_map>
#include <string>
#include <cstdint>
#include <cstddef>

namespace weapon_names {
struct entry { uint8_t field_offset; const char* name; };
static constexpr entry fields[] = {
    {0x00, "ExplosiveMine"},
    {0x01, "PlayerTurret"},
    {0x02, "Explosion"},
    {0x03, "StunMine"},
    {0x04, "ReturnMark"},
    {0x05, "Electricity"},
    {0x06, "Fire"},
    {0x07, "TeleportGrenade"},
    {0x08, "ClownGrenade"},
    {0x09, "BuffGrenade"},
    {0x0A, "StunMineGrenade"},
    {0x0B, "Cleaver"},
    {0x0C, "DeagleClown"},
    {0x0D, "EventSPAS"},
    {0x0E, "GhostHands"},
    {0x0F, "PudgeExplosion"},
    {0x10, "GhostCloneExplosion"},
    {0x11, "Chandelier"},
    {0x12, "None"},
    {0x13, "G22"},
    {0x14, "USP"},
    {0x15, "P350"},
    {0x16, "Deagle"},
    {0x17, "Tec9"},
    {0x18, "Five-SeveN"},
    {0x19, "Berettas"},
    {0x1A, "UMP45"},
    {0x1B, "Akimbo Uzi"},
    {0x1C, "MP7"},
    {0x1D, "P90"},
    {0x1E, "MP5"},
    {0x1F, "MAC10"},
    {0x20, "VAL"},
    {0x21, "M4A1"},
    {0x22, "AKR"},
    {0x23, "AKR12"},
    {0x24, "M4"},
    {0x25, "M16"},
    {0x26, "FAMAS"},
    {0x27, "FN FAL"},
    {0x28, "AWM"},
    {0x29, "M40"},
    {0x2A, "M110"},
    {0x2B, "Mallard"},
    {0x2C, "SM1014"},
    {0x2D, "FabM"},
    {0x2E, "M60"},
    {0x2F, "SPAS"},
    {0x30, "Knife"},
    {0x31, "Hands"},
    {0x32, "HE Grenade"},
    {0x33, "Smoke Grenade"},
    {0x34, "Flash Grenade"},
    {0x35, "Molotov"},
    {0x36, "Incendiary"},
    {0x37, "Bomb"},
    {0x38, "Defuser"},
    {0x39, "Defuse Kit"},
    {0x3A, "Vest"},
    {0x3B, "Vest + Helmet"},
};
static_assert(sizeof(fields) / sizeof(fields[0]) >= 50, "weapon name dump incomplete");
static constexpr size_t kBytes = 0x3C;  // fields 0x00 .. 0x3B

// A candidate static-fields allocation must hold mostly distinct, small ID
// values. This rejects pointer arrays, class-name strings and zeroed fields.
inline bool decode(const uint8_t* raw, std::unordered_map<int, const char*>& out) {
    std::array<bool, 256> unique{};
    int plausible_values = 0, distinct = 0;
    std::unordered_map<int, const char*> decoded;
    for (const entry& e : fields) {
        if (e.field_offset >= kBytes) return false;
        const unsigned value = raw[e.field_offset];
        if (value == 0 || value > 200) continue;
        ++plausible_values;
        if (!unique[value]) { unique[value] = true; ++distinct; }
        // Duplicate IDs are not associated with potentially wrong names.
        if (decoded.find(static_cast<int>(value)) == decoded.end())
            decoded[static_cast<int>(value)] = source_catalog110::normalize_weapon_name(e.name);
    }
    if (plausible_values < 44 || distinct < 40) return false;
    out.swap(decoded);
    return true;
}

inline const char* lookup(int weapon_id) {
    if (weapon_id < 1 || weapon_id > 4095 || proc::pid <= 0 || !proc::lib)
        return nullptr;
    static int cached_pid = -1;
    static uint64_t cached_lib = 0;
    static long long last_attempt = -15000;
    static bool loaded = false;
    static std::unordered_map<int, const char*> id_to_name;
    if (cached_pid != proc::pid || cached_lib != proc::lib) {
        cached_pid = proc::pid;
        cached_lib = proc::lib;
        loaded = false;
        last_attempt = -15000;
        id_to_name.clear();
    }
    const long long now = diag::now_ms();
    if (!loaded && (last_attempt < 0 || now - last_attempt >= 15000)) {
        last_attempt = now;
        // The exact WeaponIds typeinfo RVA comes from the source dump.
        const uint64_t klass = class_at(0xCD2C9E0);
        if (plausible(klass)) {
            // Unity 6 layouts can shift static_fields within Il2CppClass.
            // Probe only aligned pointer fields in the class, at low frequency.
            // Check probable offsets first to limit memory traffic.
            static constexpr uint16_t candidates[] = {
                0xB8,0xC0,0xC8,0xD0,0xD8,0xE0,0xA8,0xB0,
                0xE8,0xF0,0xF8,0x100,0x108,0x110,0x118,0x120,0x128,
                0x130,0x138,0x140,0x148,0x150,0x158,0x160
            };
            for (uint16_t offset : candidates) {
                const uint64_t address = rpm<uint64_t>(klass + offset);
                if (!plausible(address)) continue;
                std::array<uint8_t, kBytes> bytes{};
                if (!mem_read(address, bytes.data(), bytes.size())) continue;
                if (decode(bytes.data(), id_to_name)) {
                    loaded = true;
                    diag::log("WEAPON", "game WeaponIds mapping loaded count=%zu", id_to_name.size());
                    break;
                }
            }
        }
    }
    const auto it = id_to_name.find(weapon_id);
    return it == id_to_name.end() ? nullptr : it->second;
}
} // namespace weapon_names
