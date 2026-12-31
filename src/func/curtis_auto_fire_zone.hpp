#pragma once
// Adapted from Curtis src/func/trigger_logic.hpp. Screen coordinates in pixels.
// The projected zone is a conservative approximation, not a native hitbox.
#include <algorithm>
#include <cmath>
namespace curtis_auto_fire_zone {
inline bool contains(float head_x,float head_y,float foot_x,float foot_y,
                     float cross_x,float cross_y,bool head_only) noexcept {
    if (!std::isfinite(head_x) || !std::isfinite(head_y) ||
        !std::isfinite(foot_x) || !std::isfinite(foot_y) ||
        !std::isfinite(cross_x) || !std::isfinite(cross_y)) return false;
    const float dx=foot_x-head_x, dy=foot_y-head_y;
    const float height=std::hypot(dx,dy);
    if (height < 4.f || dy <= 0.f) return false;
    if (std::hypot(cross_x-head_x,cross_y-head_y) <= height*.045f) return true;
    if (head_only) return false;
    const float t=((cross_x-head_x)*dx+(cross_y-head_y)*dy)/(height*height);
    if (t < .15f || t > .65f) return false;
    return std::hypot(cross_x-(head_x+t*dx),cross_y-(head_y+t*dy)) <= height*.075f;
}
}
