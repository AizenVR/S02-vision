#pragma once
#include <cstdint>
#include "offsets_authoritative_110.hpp"

// Compatibility names for older modules. All verified values are taken
// directly from the supplied 1.1.0 authoritative profile.
namespace offsets110 {
inline constexpr uint64_t player_local = astra::offsets::field::mfc::kLocalOwned;
inline constexpr uint64_t player_team = astra::offsets::field::ake::kTeam;
inline constexpr uint64_t net_object_id = astra::offsets::field::mfc::kNetObjectId;
inline constexpr uint64_t player_stats = astra::offsets::field::ake::kStats;
inline constexpr uint64_t stats_hp = astra::offsets::field::ylw::kHp;
inline constexpr uint64_t stats_max_hp = astra::offsets::field::ylw::kMaxHp;
inline constexpr uint64_t player_typeinfo = astra::offsets::typeinfo::kPlayer;
inline constexpr uint64_t weapon_context_in_part = astra::offsets::field::uyg::kWeaponContext;
inline constexpr uint64_t recoil_context_in_part = astra::offsets::field::uyg::kRecoilContext;
inline constexpr uint64_t recoil_state_in_part = astra::offsets::field::uyg::kRecoilState;
inline constexpr uint64_t accuracy_context_in_part = astra::offsets::field::uyg::kAccuracyContext;
inline constexpr uint64_t active_weapon_in_part = astra::offsets::field::uyg::kActiveWeapon;
}
