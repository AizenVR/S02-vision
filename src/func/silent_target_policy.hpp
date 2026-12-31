#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace silent_target_policy {
constexpr long long kMaxSampleAgeMs = 220;
constexpr float kPi = 3.14159265358979323846f;
inline float radius_px(float half_angle_deg, float vertical_fov_deg, float screen_h) {
    if (!std::isfinite(half_angle_deg) || !std::isfinite(vertical_fov_deg) ||
        !std::isfinite(screen_h) || screen_h <= 0.f) return 0.f;
    const float half = std::clamp(half_angle_deg, 1.f, 85.f);
    const float vfov = std::clamp(vertical_fov_deg, 1.f, 179.f);
    const float r = screen_h * .5f * std::tan(half * kPi / 180.f) /
                    std::tan(vfov * .5f * kPi / 180.f);
    return std::isfinite(r) ? std::clamp(r, 4.f, screen_h * 4.f) : 0.f;
}
inline bool eligible(int hp, float distance, float max_distance,
                     long long sampled_at_ms, long long now_ms) {
    return hp > 0 && std::isfinite(distance) && distance >= 0.f &&
        distance <= max_distance && sampled_at_ms > 0 && now_ms >= sampled_at_ms &&
        now_ms - sampled_at_ms <= kMaxSampleAgeMs;
}
inline bool within_circle(float screen_x, float screen_y, float cx, float cy, float radius) {
    if (!std::isfinite(screen_x) || !std::isfinite(screen_y) || radius <= 0.f) return false;
    const float dx = screen_x - cx, dy = screen_y - cy;
    return dx * dx + dy * dy <= radius * radius;
}
}
