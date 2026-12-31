#pragma once
#include <cstddef>
#include <cstdint>

namespace xuwyx::recovered {
// Local curve-key layout used by both grenade physics and weapon prediction.
struct CurveKey {
    float time;
    float value;
    float in_tangent;
    float out_tangent;
    std::uint32_t weighted_mode;
    float in_weight;
    float out_weight;
};
static_assert(sizeof(CurveKey) == 28);
enum class CurveWrap : int { PingPong = 0, Loop = 1, Clamp = 2 };
struct Curve {
    const CurveKey* keys{};
    std::size_t count{};
    CurveWrap before = CurveWrap::Clamp;
    CurveWrap after = CurveWrap::Clamp;
};
// Native 0x2c2020, 0x2c1e40 and 0x2c1cc8 respectively.
float inverse_bezier_time(float value,float control1,float control2) noexcept;
float evaluate_curve_segment(float time,const CurveKey& left,const CurveKey& right) noexcept;
bool evaluate_curve(float time,const Curve& curve,float& output) noexcept;
}
