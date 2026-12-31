#pragma once
// Fire Check driven by validated magazine changes. The first shot cannot be
// predicted from ammo alone; only a subsequent decrease establishes a shot.
#include <cstdint>

namespace aim_fire_check {

constexpr std::int64_t kShotHoldMs = 230;
constexpr std::int64_t kMaxSampleGapMs = 500;
constexpr unsigned kMaxShotDelta = 8;

struct Identity {
    int pid = -1;
    std::uint64_t library = 0;
    std::uint64_t epoch = 0;
    std::uint64_t player = 0;
    std::uint32_t network_id = 0;
    std::uint64_t weapon = 0;
    std::uint32_t weapon_id = 0;

    bool valid() const noexcept {
        return pid > 0 && library && epoch && player && network_id &&
               weapon && weapon_id >= 1 && weapon_id <= 4095;
    }
    bool operator==(const Identity& rhs) const noexcept {
        return pid == rhs.pid && library == rhs.library && epoch == rhs.epoch &&
               player == rhs.player && network_id == rhs.network_id &&
               weapon == rhs.weapon && weapon_id == rhs.weapon_id;
    }
};

struct Observation {
    Identity identity{};
    std::uint8_t magazine = 0;
    std::uint16_t reserve = 0;
};

enum class Reason {
    SourceUnavailable, Baseline, WaitingForShot, RecentShot,
    EmptyMagazine, Reload, Gap, UnexpectedDelta
};

inline const char* reason_name(Reason reason) noexcept {
    switch (reason) {
        case Reason::SourceUnavailable: return "ammo_unavailable";
        case Reason::Baseline: return "baseline";
        case Reason::WaitingForShot: return "waiting_for_shot";
        case Reason::RecentShot: return "recent_shot";
        case Reason::EmptyMagazine: return "empty_magazine";
        case Reason::Reload: return "reload";
        case Reason::Gap: return "sample_gap";
        case Reason::UnexpectedDelta: return "unexpected_ammo_delta";
    }
    return "unknown";
}

struct Decision {
    bool allow = false;
    Reason reason = Reason::SourceUnavailable;
};

struct State {
    Identity identity{};
    std::uint8_t previous_magazine = 0;
    std::uint16_t previous_reserve = 0;
    std::int64_t previous_sample_ms = -1;
    std::int64_t last_shot_ms = -1;
    bool initialized = false;

    void reset() noexcept { *this = State{}; }

    Decision observe(const Observation* sample, std::int64_t now_ms) noexcept {
        if (!sample || !sample->identity.valid() || now_ms < 0) {
            last_shot_ms = -1;  // An invalid read must never enable aim.
            return {false, Reason::SourceUnavailable};
        }
        if (!initialized || !(identity == sample->identity) ||
            previous_sample_ms < 0 || now_ms < previous_sample_ms) {
            identity = sample->identity;
            previous_magazine = sample->magazine;
            previous_reserve = sample->reserve;
            previous_sample_ms = now_ms;
            last_shot_ms = -1;
            initialized = true;
            return {false, Reason::Baseline};
        }
        const std::int64_t elapsed = now_ms - previous_sample_ms;
        const unsigned previous = previous_magazine;
        previous_magazine = sample->magazine;
        previous_reserve = sample->reserve;
        previous_sample_ms = now_ms;
        if (elapsed > kMaxSampleGapMs) {
            last_shot_ms = -1;
            return {false, Reason::Gap};
        }
        if (sample->magazine > previous) {
            last_shot_ms = -1;
            return {false, Reason::Reload};
        }
        if (sample->magazine < previous) {
            const unsigned decrement = previous - sample->magazine;
            if (decrement > kMaxShotDelta) {
                last_shot_ms = -1;
                return {false, Reason::UnexpectedDelta};
            }
            last_shot_ms = now_ms;
        }
        // A transition 1 -> 0 is the final shot, not a reason to suppress
        // that shot's correction. Only reject an empty magazine once the
        // recent-shot window has expired.
        if (last_shot_ms >= 0 && now_ms - last_shot_ms <= kShotHoldMs)
            return {true, Reason::RecentShot};
        if (!sample->magazine) return {false, Reason::EmptyMagazine};
        return {false, Reason::WaitingForShot};
    }
};

} // namespace aim_fire_check
