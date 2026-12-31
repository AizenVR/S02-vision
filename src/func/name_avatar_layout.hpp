#pragma once

// Pure geometry for a circular avatar directly before the ESP nickname.
// No Android, EGL or game-memory dependency (host-unit-testable).
#include <algorithm>
#include <cmath>

namespace name_avatar_layout {
struct Placement {
    float x = 0.f;
    float y = 0.f;
    float text_x = 0.f;
    float text_y = 0.f;
    float avatar_x = 0.f;
    float avatar_y = 0.f;
    float avatar_size = 0.f;
    float total_width = 0.f;
    float total_height = 0.f;
};

inline Placement above(float cx, float box_top, float text_w, float text_h,
                       float screen_w, float screen_h, bool avatar_enabled) {
    Placement p{};
    if (!std::isfinite(cx) || !std::isfinite(box_top) ||
        !std::isfinite(text_w) || !std::isfinite(text_h) ||
        !std::isfinite(screen_w) || !std::isfinite(screen_h) ||
        screen_w <= 0.f || screen_h <= 0.f || text_w < 0.f || text_h < 0.f)
        return p;
    // The reference uses a round portrait just larger than its nickname text.
    p.avatar_size = avatar_enabled ? std::clamp(text_h * 1.35f, 18.f, 28.f) : 0.f;
    const float gap = avatar_enabled ? std::clamp(text_h * 0.33f, 4.f, 7.f) : 0.f;
    p.total_width = p.avatar_size + gap + text_w;
    p.total_height = std::max(text_h, p.avatar_size);
    if (!std::isfinite(p.total_width) || !std::isfinite(p.total_height)) return {};
    p.x = std::floor(std::clamp(cx - p.total_width * 0.5f,
                                0.f, std::max(0.f, screen_w - p.total_width)));
    p.y = std::floor(std::clamp(box_top - p.total_height - 4.f,
                                0.f, std::max(0.f, screen_h - p.total_height)));
    p.avatar_x = p.x;
    p.avatar_y = p.y + (p.total_height - p.avatar_size) * 0.5f;
    p.text_x = p.x + p.avatar_size + gap;
    p.text_y = p.y + (p.total_height - text_h) * 0.5f;
    return p;
}
} // namespace name_avatar_layout
