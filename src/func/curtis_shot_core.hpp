#pragma once
// Shot-pair mathematics adapted from Curtis' shot_pair.hpp. This module does
// not locate, intercept or write to the target's shot generator. Real-time
// application is forbidden until the target adapter verifies generator ABI.
#include "../other/vector3.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
namespace vision_shot_pair {
struct Look { float pitch{},yaw{}; };
struct Ray { Vector3 origin{},direction{}; };
struct Snapshot {
    int pid{-1}; uint64_t base{},epoch{},command{},generator{};
    uint32_t token{}; long long sampled_ms{};
    Ray original{}; Vector4 source_rotation{};
};
struct Pair { Look look{};Ray ray{};bool valid{}; };
inline Vector4 product(Vector4 a,Vector4 b) {
    return {a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,
            a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,
            a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,
            a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z};
}
inline Vector4 conjugate(Vector4 q) {return {-q.x,-q.y,-q.z,q.w};}
inline bool normalize(Vector3& v) {
    float n=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);
    if(!std::isfinite(n)||n<.0001f)return false;
    v=v/n;return true;
}
inline bool valid_rotation(Vector4 q) {
    float n=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
    return std::isfinite(n)&&std::fabs(n-1.f)<.05f;
}
inline Vector3 rotate(Vector4 q,Vector3 v) {
    Vector4 p=product(product(q,{v.x,v.y,v.z,0.f}),conjugate(q));
    return {p.x,p.y,p.z};
}
inline Vector4 quaternion(Look look) {
    constexpr float h=.00872664625997f;
    const float p=look.pitch*h,y=look.yaw*h;
    return product({0,std::sin(y),0,std::cos(y)},{std::sin(p),0,0,std::cos(p)});
}
inline bool solve(Vector3 target_direction,Vector3 bias,Look& result) {
    if(!normalize(target_direction)||!normalize(bias))return false;
    const float radius=std::hypot(bias.y,bias.z);
    if(radius<.0001f||std::fabs(target_direction.y)>radius)return false;
    const float pitch=std::atan2(bias.y,bias.z)-std::asin(std::clamp(target_direction.y/radius,-1.f,1.f));
    const float z=std::sin(pitch)*bias.y+std::cos(pitch)*bias.z;
    result.pitch=std::remainder(pitch*57.2957795f,360.f);
    result.yaw=std::remainder((std::atan2(target_direction.x,target_direction.z)-
                              std::atan2(bias.x,z))*57.2957795f,360.f);
    return std::isfinite(result.pitch)&&std::isfinite(result.yaw)&&
           std::fabs(result.pitch)<=89.f;
}
inline Pair plan(const Snapshot& snapshot,Vector3 target) {
    Pair out{};
    if(snapshot.pid<=0||!snapshot.base||!snapshot.epoch||!snapshot.command||
       !snapshot.token||!snapshot.generator||snapshot.sampled_ms<=0||
       !valid_rotation(snapshot.source_rotation))return out;
    Vector3 original=snapshot.original.direction;
    if(!normalize(original))return out;
    const Vector3 bias=rotate(conjugate(snapshot.source_rotation),original);
    if(!solve(target-snapshot.original.origin,bias,out.look))return out;
    out.ray={snapshot.original.origin,rotate(quaternion(out.look),bias)};
    if(!normalize(out.ray.direction))return out;
    out.valid=true;return out;
}
struct GeneratorEvidence {
    bool target_build_verified{};
    bool generator_entry_verified{};
    bool generator_exit_verified{};
    bool command_layout_verified{};
    bool owner_thread_verified{};
};
inline bool can_apply(const GeneratorEvidence& evidence) {
    return evidence.target_build_verified && evidence.generator_entry_verified &&
           evidence.generator_exit_verified && evidence.command_layout_verified &&
           evidence.owner_thread_verified;
}
// The target adapter must atomically verify the source snapshot and apply
// both changes while the generator's owning thread is paused. No VISION
// adapter provides this contract yet; a camera write is not a substitute.
struct Action {
    virtual ~Action()=default;
    virtual bool apply_pair(const Snapshot& expected,const Pair& desired)=0;
};
inline bool execute(Action& action,const GeneratorEvidence& evidence,
                    const Snapshot& frame,const Pair& pair) {
    return pair.valid && can_apply(evidence) && action.apply_pair(frame,pair);
}
} // namespace vision_shot_pair
