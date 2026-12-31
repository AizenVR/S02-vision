#pragma once
#include <algorithm>
#include <cmath>
namespace esp_box_tint {
struct Rgba { float r{},g{},b{},a{}; };
inline Rgba resolve(Rgba base,float distance,float max_distance,bool gradient) noexcept {
    auto safe=[](float v,float fallback) { return std::isfinite(v) ? std::clamp(v,0.f,1.f) : fallback; };
    base={safe(base.r,1.f),safe(base.g,1.f),safe(base.b,1.f),safe(base.a,1.f)};
    if (!gradient || !std::isfinite(distance) || !std::isfinite(max_distance) || max_distance<=0.f)
        return base;
    const float proportion=std::clamp(distance/max_distance,0.f,1.f);
    const float brightness=1.f-.36f*proportion;
    return {base.r*brightness,base.g*brightness,base.b*brightness,base.a};
}
}
