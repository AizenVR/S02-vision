#pragma once
// Exact Curtis aim smoothing curve, with a verified input adapter for VISION.
#include "vibehack_aim_core.hpp"
#include <algorithm>
#include <cmath>
namespace vision_curtis_aim {
inline float aim_fraction(float speed) {
    const float s=std::clamp(speed,1.f,100.f)/100.f;
    return std::clamp(s*s,.002f,1.f);
}
inline float aim_alpha(float fraction,float seconds) {
    if(!(seconds>.0001f))seconds=.016f;
    const float keep=std::clamp(1.f-fraction,0.f,1.f);
    return std::clamp(1.f-std::pow(keep,seconds/.016f),.001f,1.f);
}
// VISION's smooth_ms: zero=instant, 500=very slow. Curtis' slider speed
// runs 1..100: 100=instant, 1=very slow. The conversion is explicit.
inline float speed_from_smooth_ms(float ms) {
    return std::clamp(100.f-ms*.198f,1.f,100.f);
}
inline vibehack_aim::Solution solve(vibehack_aim::Vec3 eye,
        vibehack_aim::Angles current, vibehack_aim::Vec3 target,
        float seconds,float smooth_ms) {
    vibehack_aim::Solution out{};
    if(!std::isfinite(current.pitch)||!std::isfinite(current.yaw)||
       std::fabs(current.pitch)>89.5f||!std::isfinite(seconds)||
       seconds<=0.f||seconds>.1f||!std::isfinite(smooth_ms)||
       smooth_ms<0.f||smooth_ms>500.f) return out;
    vibehack_aim::Angles requested{};
    if(!vibehack_aim::target_angles(eye,target,requested))return out;
    const float fraction=aim_fraction(speed_from_smooth_ms(smooth_ms));
    const float alpha=fraction>=.999f?1.f:aim_alpha(fraction,seconds);
    const float pe=requested.pitch-current.pitch;
    const float ye=vibehack_aim::wrap(requested.yaw-current.yaw);
    const float effective=std::hypot(pe,ye)<.1f?1.f:alpha;
    out.current_yaw=current.yaw;out.current_pitch=current.pitch;
    out.pitch=std::clamp(current.pitch+pe*effective,-89.f,89.f);
    out.yaw=vibehack_aim::wrap(current.yaw+ye*effective);
    out.pitch_delta=out.pitch-current.pitch;
    out.yaw_delta=vibehack_aim::wrap(out.yaw-current.yaw);
    out.view=vibehack_aim::view_quaternion(out.yaw,out.pitch);
    out.horizontal=vibehack_aim::yaw_quaternion(out.yaw);
    out.valid=std::isfinite(out.pitch)&&std::isfinite(out.yaw)&&
              std::isfinite(out.view.w)&&std::isfinite(out.horizontal.w);
    return out;
}
}
