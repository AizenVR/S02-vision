#pragma once
namespace aim_candidate_gate {
constexpr bool needs_scan(bool aim_enabled) noexcept { return aim_enabled; }
constexpr bool should_collect(bool aim_enabled, int team) noexcept {
    return aim_enabled && (team == 1 || team == 2);
}
}
