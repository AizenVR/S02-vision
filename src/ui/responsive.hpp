// Compact mobile UI layout with a dedicated bottom-bar touch zone.
// Pure geometry: can be verified on the host without Android dependencies.
#pragma once
#include <algorithm>
#include <cmath>

namespace ui::responsive {

struct Layout {
    float scale;
    float menu_width;
    float menu_height;
    float sidebar_width;
    float footer_height;
    float tab_strip_height;
    float logo_height;
    float preview_width;
    float preview_gap;
    bool show_preview;
    float menu_bottom_limit;  // Menu and preview must stay above this Y coordinate.
    float top_margin;

    float pair_width() const {
        return menu_width + (show_preview ? preview_gap + preview_width : 0.f);
    }
    float default_y() const {
        return top_margin + std::max(0.f, (menu_bottom_limit - top_margin - menu_height) * 0.5f);
    }
    float max_drag_y() const {
        return std::max(0.f, menu_bottom_limit - menu_height);
    }
};

// Must match the visual bar touch window in bar.cpp.
inline float bottom_bar_touch_top(float width, float height) {
    const float sc = std::clamp(std::min(width / 1600.f, height / 720.f), 0.65f, 1.6f);
    const float bh = std::clamp(5.5f * sc, 4.f, 9.f);
    return height - bh - 10.f - 36.f * sc;
}

inline Layout compute(float width, float height, bool preview_requested) {
    const float vw = std::max(1.f, width);
    const float vh = std::max(1.f, height);
    const float margin = std::clamp(vh * 0.016f, 6.f, 20.f);
    // Keep a real gap between the movable menu and the touchable bar.
    const float reserved_bar_top = bottom_bar_touch_top(vw, vh);
    const float menu_bottom_limit = std::max(margin, reserved_bar_top - std::clamp(vh * 0.016f, 7.f, 14.f));
    const float available_w = std::max(1.f, vw - 2.f * margin);
    const float available_h = std::max(1.f, menu_bottom_limit - 2.f * margin);

    // v1.0.65 scaled the panel to almost 100% of the height, blocking the bar.
    // Favor the original compact footprint and never enlarge past design size.
    const float preferred_h = available_h * 0.76f;
    const float with_preview = std::min({available_w / 1468.f, preferred_h / 720.f, 1.f});
    const float without_preview = std::min({available_w / 1120.f, preferred_h / 720.f, 1.f});
    // Small phones should prioritize readable controls over the optional card.
    const bool show_preview = preview_requested && vw >= 1250.f && vh >= 650.f && with_preview >= 0.55f;
    const float scale = std::max(0.05f, show_preview ? with_preview : without_preview);
    return {scale,
            1120.f * scale, 720.f * scale,
            234.f * scale, 38.f * scale, 62.f * scale, 192.f * scale,
            330.f * scale, 18.f * scale,
            show_preview, menu_bottom_limit, margin};
}

} // namespace ui::responsive
