#pragma once
// Screen-space anchor policy shared by the live ESP and the 3D preview.
namespace esp_line_geometry {
struct Point { float x{}, y{}; };
struct Segment { Point start{}, end{}; };
inline constexpr int kBottom = 0;
inline constexpr int kTop = 1;
inline constexpr int kCenter = 2;
inline constexpr int normalized(int mode) noexcept {
    return mode == kTop || mode == kCenter ? mode : kBottom;
}
inline constexpr const char* label(int mode) noexcept {
    return normalized(mode) == kTop ? "Topo" :
           normalized(mode) == kCenter ? "Centro" : "Baixo";
}
inline constexpr Segment anchors(float screen_width, float screen_height,
                                  float x1, float y1, float x2, float y2,
                                  int mode) noexcept {
    const float view_x = screen_width * 0.5f;
    const float target_x = (x1 + x2) * 0.5f;
    switch (normalized(mode)) {
    case kTop: return {{view_x, 0.f}, {target_x, y1}};
    case kCenter: return {{view_x, screen_height * 0.5f},
                          {target_x, (y1 + y2) * 0.5f}};
    default: return {{view_x, screen_height}, {target_x, y2}};
    }
}
} // namespace esp_line_geometry
