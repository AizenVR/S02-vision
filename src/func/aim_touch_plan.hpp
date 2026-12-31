#pragma once
// Android touchscreen gestures: plan only, no process access and no game-memory writes.
// Coordinates are in the landscape display space used by the overlay.
#include <algorithm>
#include <cmath>

namespace aim_touch_plan {
inline constexpr float kAnchorX = .69f;
inline constexpr float kAnchorY = .48f;
inline constexpr float kMinErrorPx = 2.f;
inline constexpr float kMaxSwipePx = 44.f;
inline constexpr int kSwipeDurationMs = 48;
inline constexpr long long kMinIntervalMs = 95;
inline constexpr long long kMaxQueueAgeMs = 140;
struct Swipe { int x1{}, y1{}, x2{}, y2{}, duration{}; bool valid{}; };
inline Swipe plan(float width,float height,float error_x,float error_y,float smooth) noexcept {
    if(!std::isfinite(width)||!std::isfinite(height)||width<320.f||height<240.f||
       !std::isfinite(error_x)||!std::isfinite(error_y)||!std::isfinite(smooth)) return {};
    if (std::hypot(error_x,error_y) < kMinErrorPx) return {};
    // Do not interpret arbitrary target jumps as unlimited finger motion.
    const float response = .36f/std::sqrt(std::clamp(smooth,1.f,30.f));
    const float dx = std::clamp(error_x*response,-kMaxSwipePx,kMaxSwipePx);
    const float dy = std::clamp(error_y*response,-kMaxSwipePx,kMaxSwipePx);
    const int x1=int(std::lround(width*kAnchorX)), y1=int(std::lround(height*kAnchorY));
    const int x2=std::clamp(x1+int(std::lround(dx)),1,int(width)-2);
    const int y2=std::clamp(y1+int(std::lround(dy)),1,int(height)-2);
    if(x2==x1 && y2==y1) return {};
    return {x1,y1,x2,y2,kSwipeDurationMs,true};
}
} // namespace aim_touch_plan
