#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace health_delta_tracker {

// The source must supply current, identity-validated enemy snapshots in world metres.
// Timestamps are monotonic milliseconds from the same clock as now_ms.
struct Sample {
    std::uint64_t object = 0;
    std::uint32_t network_id = 0;
    int health = 0;
    std::int64_t sampled_ms = 0;
    float x = 0.f, y = 0.f, z = 0.f;
};

struct Event {
    std::uint32_t network_id = 0;
    int hp_loss = 0;
    std::int64_t detected_ms = 0;
    float x = 0.f, y = 0.f, z = 0.f;
};

class Tracker {
public:
    static constexpr std::int64_t kMaxSampleAgeMs = 450;
    static constexpr std::int64_t kMaxTransitionMs = 1200;
    static constexpr std::int64_t kExpireMs = 1500;
    static constexpr std::size_t kMaxActors = 96;
    static constexpr std::size_t kMaxEvents = 24;

    void reset() noexcept { previous_.clear(); }

    std::vector<Event> consume(const std::vector<Sample>& snapshots, std::int64_t now_ms) {
        std::vector<Event> events;
        if (now_ms <= 0) { reset(); return events; }
        events.reserve(std::min(kMaxEvents, snapshots.size()));

        for (const Sample& sample : snapshots) {
            if (!valid(sample, now_ms)) continue;
            auto it = previous_.find(sample.network_id);
            if (it == previous_.end()) {
                if (previous_.size() >= kMaxActors) continue;
                previous_.emplace(sample.network_id,
                    Previous{sample.object, sample.health, sample.sampled_ms, now_ms});
                continue;
            }

            Previous& previous = it->second;
            if (previous.object != sample.object) {
                previous = {sample.object, sample.health, sample.sampled_ms, now_ms};
                continue;
            }
            if (sample.sampled_ms <= previous.sampled_ms) continue;

            const auto gap = sample.sampled_ms - previous.sampled_ms;
            const int delta = previous.health - sample.health;
            if (gap <= kMaxTransitionMs && delta > 0 && delta <= 100 &&
                events.size() < kMaxEvents) {
                events.push_back({sample.network_id, delta, now_ms,
                                  sample.x, sample.y, sample.z});
            }
            previous = {sample.object, sample.health, sample.sampled_ms, now_ms};
        }

        for (auto it = previous_.begin(); it != previous_.end();) {
            if (now_ms < it->second.last_seen_ms ||
                now_ms - it->second.last_seen_ms > kExpireMs) {
                it = previous_.erase(it);
            } else {
                ++it;
            }
        }
        return events;
    }

private:
    struct Previous {
        std::uint64_t object;
        int health;
        std::int64_t sampled_ms;
        std::int64_t last_seen_ms;
    };
    std::unordered_map<std::uint32_t, Previous> previous_;

    static bool valid(const Sample& s, std::int64_t now_ms) noexcept {
        return s.object != 0 && s.network_id != 0 &&
            s.health > 0 && s.health <= 100 && s.sampled_ms > 0 &&
            s.sampled_ms <= now_ms && now_ms - s.sampled_ms <= kMaxSampleAgeMs &&
            std::isfinite(s.x) && std::isfinite(s.y) && std::isfinite(s.z) &&
            std::fabs(s.x) < 100000.f && std::fabs(s.y) < 100000.f &&
            std::fabs(s.z) < 100000.f;
    }
};

} // namespace health_delta_tracker
