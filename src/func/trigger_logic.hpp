#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace trigger_logic {
// Pure targeting/timing logic. Does not inject input or access a game process.
inline bool crosshair_over_body(float center_x, float center_y,
                                float foot_x, float foot_y,
                                float head_x, float head_y, float margin_px) noexcept {
    if (!std::isfinite(center_x) || !std::isfinite(center_y) ||
        !std::isfinite(foot_x) || !std::isfinite(foot_y) ||
        !std::isfinite(head_x) || !std::isfinite(head_y) ||
        !std::isfinite(margin_px)) return false;
    const float height = std::fabs(foot_y - head_y);
    if (height < 5.f || height > 10000.f) return false;
    const float half_width = std::clamp(height * 0.20f, 2.f, 200.f) +
                             std::clamp(margin_px, 0.f, 20.f);
    const float mid_x = (foot_x + head_x) * 0.5f;
    const float top = std::min(foot_y, head_y) - margin_px;
    const float bottom = std::max(foot_y, head_y) + margin_px;
    return std::fabs(center_x - mid_x) <= half_width &&
           center_y >= top && center_y <= bottom;
}

struct Tracker {
    int pid = -1;
    uint32_t local_id = 0;
    uint32_t target_id = 0;
    long long since_ms = 0;
    long long last_fire_ms = 0;
    bool has_fired = false;

    void reset() noexcept { *this = {}; }
    bool update(int process, uint32_t local, uint32_t target, long long now_ms,
                float confirm_ms, float cooldown_ms) noexcept {
        if (process <= 0 || local == 0 || now_ms <= 0) {
            reset();
            return false;
        }
        if (process != pid || local != local_id ||
            (has_fired && now_ms < last_fire_ms)) {
            reset();
            pid = process;
            local_id = local;
        }
        if (target == 0) {
            target_id = 0;
            since_ms = 0;
            return false;
        }
        if (target != target_id || since_ms <= 0 || now_ms < since_ms) {
            target_id = target;
            since_ms = now_ms;
        }
        const long long confirm = static_cast<long long>(std::clamp(
            std::isfinite(confirm_ms) ? confirm_ms : 80.f, 0.f, 500.f));
        const long long cooldown = static_cast<long long>(std::clamp(
            std::isfinite(cooldown_ms) ? cooldown_ms : 280.f, 100.f, 1500.f));
        if (now_ms - since_ms < confirm ||
            (has_fired && now_ms - last_fire_ms < cooldown)) return false;
        last_fire_ms = now_ms;
        has_fired = true;
        return true;
    }
};
}
