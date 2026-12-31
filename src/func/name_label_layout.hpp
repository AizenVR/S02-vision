#pragma once
#include <algorithm>
#include <cmath>

namespace name_label_layout {
struct Point { float x = 0.f, y = 0.f; };
// Centers a name above the player's top box edge, not below the feet.
// Keep labels inside the viewport when close to the top/side edge.
inline Point above(float center_x, float box_top_y, float text_width,
                   float text_height, float screen_width, float screen_height) {
    if (!std::isfinite(center_x) || !std::isfinite(box_top_y) ||
        !std::isfinite(text_width) || !std::isfinite(text_height) ||
        !std::isfinite(screen_width) || !std::isfinite(screen_height) ||
        screen_width <= 0.f || screen_height <= 0.f ||
        text_width < 0.f || text_height < 0.f)
        return {};
    return {std::round(std::clamp(center_x - text_width * .5f, 0.f,
                                std::max(0.f, screen_width - text_width))),
            std::round(std::clamp(box_top_y - text_height - 4.f, 0.f,
                                std::max(0.f, screen_height - text_height)))};
}
}
