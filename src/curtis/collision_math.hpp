
// ================================================================================
// --------------------------------------------------
// * Telegram Bot: @imguisource_bot
// * ImGui Source: t.me/ImGui_Source_FIXNEY
// * shit src 🧨: t.me/il2cpp_src
// --------------------------------------------------
// ================================================================================

#pragma once
#include "../other/vector3.h"
#include <cmath>
#include <cstdint>

// Independent collision math: does not alter the renderer's matrix layout.
struct collision_matrix {
    float m11{},m12{},m13{},m14{},m21{},m22{},m23{},m24{};
    float m31{},m32{},m33{},m34{},m41{},m42{},m43{},m44{};
};
namespace collision_math {
inline constexpr uint64_t address_limit=0x0001000000000000ULL;
inline bool finite_position(const Vector3& p) {
    return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&
           std::fabs(p.x)<100000.f&&std::fabs(p.y)<100000.f&&std::fabs(p.z)<100000.f;
}
inline Vector4 multiply(const collision_matrix& m,const Vector4& v) {
    return {m.m11*v.x+m.m21*v.y+m.m31*v.z+m.m41*v.w,
            m.m12*v.x+m.m22*v.y+m.m32*v.z+m.m42*v.w,
            m.m13*v.x+m.m23*v.y+m.m33*v.z+m.m43*v.w,
            m.m14*v.x+m.m24*v.y+m.m34*v.z+m.m44*v.w};
}
inline Vector3 rotate(const Vector4& q,const Vector3& v) {
    const Vector3 axis{q.x,q.y,q.z},cross=Vector3::Cross(axis,v);
    return v+cross*(2.f*q.w)+Vector3::Cross(axis,cross)*2.f;
}
}
