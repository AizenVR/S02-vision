#pragma once
// Reference-style loss trail. Presentation only; the live HP is never modified.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace esp_health_trail {
struct Entry {
    uint32_t net_id = 0;
    uint64_t epoch = 0;
    uint32_t round = 0;
    float displayed_hp = 100.f;
    int previous_hp = 100;
    long long timestamp_ms = 0;
};
class Cache {
    std::unordered_map<uint64_t, Entry> entries_;
public:
    void clear() { entries_.clear(); }
    float sample(uint64_t object, uint32_t net_id, uint64_t epoch,
                 uint32_t round, int health, long long now_ms) {
        if (!object || !net_id || !epoch || now_ms <= 0) return 0.f;
        const int hp = std::clamp(health, 0, 100);
        if (entries_.size() > 64) {
            for (auto it = entries_.begin(); it != entries_.end();) {
                if (now_ms - it->second.timestamp_ms > 1500) it = entries_.erase(it);
                else ++it;
            }
            if (entries_.size() > 64) entries_.clear();
        }
        auto& entry = entries_[object];
        if (entry.net_id != net_id || entry.epoch != epoch || entry.round != round ||
            entry.timestamp_ms <= 0 || now_ms < entry.timestamp_ms ||
            now_ms - entry.timestamp_ms > 1000) {
            entry = {net_id, epoch, round, float(hp), hp, now_ms};
            return entry.displayed_hp;
        }
        const float delta = std::clamp(float(now_ms - entry.timestamp_ms) * .001f, 0.f, .8f);
        if (hp > entry.previous_hp) entry.displayed_hp = float(hp);
        else entry.displayed_hp = std::max(float(hp), entry.displayed_hp - delta * 180.f);
        entry.previous_hp = hp;
        entry.timestamp_ms = now_ms;
        return entry.displayed_hp;
    }
};
} // namespace esp_health_trail
