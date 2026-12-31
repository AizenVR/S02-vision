#pragma once
#include <cstdint>
namespace autowin_policy {
inline constexpr long long kMinIntervalMs = 250;
inline constexpr long long kRepeatTargetMs = 1600;
inline constexpr long long kFreshnessMs = 250;
inline bool candidate(uint64_t object, uint64_t local, uint32_t id, uint32_t live_id,
                      int local_team, int target_team, int hp,
                      long long age_ms) noexcept {
    return object >= 0x10000 && local >= 0x10000 && object != local &&
           id && id == live_id && (local_team == 1 || local_team == 2) &&
           (target_team == 1 || target_team == 2) && target_team != local_team &&
           hp > 0 && age_ms >= 0 && age_ms <= kFreshnessMs;
}
}
