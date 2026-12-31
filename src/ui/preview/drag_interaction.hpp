#pragma once
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace preview::interaction {
struct Point { float x = 0.f, y = 0.f; };
struct Region {
    Point min, max;
    bool contains(Point p, float pad = 0.f) const {
        return p.x >= min.x - pad && p.x <= max.x + pad &&
               p.y >= min.y - pad && p.y <= max.y + pad;
    }
};
struct Handle { int element = -1; Region hitbox; };
struct Motion {
    int element = -1;
    float dx = 0.f, dy = 0.f;
    bool rotate = false;
    bool released = false;
    Point pointer{};
};

// A fresh Android touch can arrive with the previous frame's coordinates.
// Arm on the first down-frame and hit-test only on the second frame.
class Controller {
    bool down_ = false;
    bool pending_ = false;
    bool rotating_ = false;
    int active_ = -1;
    Point last_{};
public:
    int active() const { return active_; }
    Motion update(bool down, Point mouse, Region card,
                  const std::vector<Handle>& handles, bool edit_mode,
                  float touch_padding = 14.f) {
        Motion result;
        if (!down || !std::isfinite(mouse.x) || !std::isfinite(mouse.y)) {
            if (down_ && !pending_ && active_ >= 0 && edit_mode) {
                result.element=active_;
                result.released=true;
                result.pointer=last_;
            }
            down_ = pending_ = rotating_ = false;
            active_ = -1;
            return result;
        }
        if (!down_) {
            down_ = pending_ = true;
            return result;
        }
        if (pending_) {
            pending_ = false;
            last_ = mouse;
            if (!card.contains(mouse)) return result;
            if (edit_mode) {
                // Prefer the smallest hit region. A full box or long snapline
                // must not steal touches from the health bar or a limb.
                float best_area = std::numeric_limits<float>::infinity();
                for (const Handle& h : handles) {
                    if (!h.hitbox.contains(mouse, touch_padding)) continue;
                    const float w=std::max(1.f,h.hitbox.max.x-h.hitbox.min.x);
                    const float t=std::max(1.f,h.hitbox.max.y-h.hitbox.min.y);
                    const float area=w*t;
                    if (area < best_area) { active_=h.element; best_area=area; }
                }
            }
            // The skinned model stays freely rotatable even while overlays
            // are editable. Dragging an ESP handle takes precedence; tapping
            // empty model space or background orbits the 3D camera.
            rotating_ = active_ < 0;
            return result;
        }
        result.dx = mouse.x - last_.x;
        result.dy = mouse.y - last_.y;
        last_ = mouse;
        if (std::fabs(result.dx) > 200.f || std::fabs(result.dy) > 200.f) {
            // Ignore touch-device discontinuities, not intentional small drags.
            return Motion{};
        }
        result.element = edit_mode ? active_ : -1;
        result.pointer = mouse;
        result.rotate = rotating_ && active_ < 0;
        return result;
    }
};

inline void move(float& x, float& y, float dx, float dy,
                 float width, float height) {
    if (!(std::isfinite(dx) && std::isfinite(dy) &&
          std::isfinite(width) && std::isfinite(height)) ||
        width <= 1.f || height <= 1.f) return;
    x = std::clamp(x + dx / width, -3.f, 3.f);
    y = std::clamp(y + dy / height, -3.f, 3.f);
}
} // namespace preview::interaction
