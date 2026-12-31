#include "../src/func/aim_human_smooth.hpp"
#include <cassert>
#include <cmath>

int main() {
    using namespace vision_human_smooth;
    const vibehack_aim::Vec3 eye{0,0,0}, target{10,6,10};
    const vibehack_aim::Angles start{0,0};
    Velocity motion{};
    auto first = solve(eye,start,target,.032f,100.f,motion);
    assert(first.valid && first.yaw > 0.f && first.yaw < 45.f);
    assert(first.pitch < 0.f && first.pitch > -30.f);
    assert(std::fabs(first.yaw_delta) <= 540.f*.032f + 1e-3f);
    assert(std::fabs(first.pitch_delta) <= 540.f*.032f + 1e-3f);
    auto second = solve(eye,{first.pitch,first.yaw},target,.032f,100.f,motion);
    assert(second.valid && second.yaw >= first.yaw);
    assert(second.pitch <= first.pitch);
    vibehack_aim::Angles current{second.pitch,second.yaw};
    for(int i=0;i<90;++i) {
        auto step=solve(eye,current,target,.032f,100.f,motion);
        assert(step.valid);
        current={step.pitch,step.yaw};
    }
    assert(std::fabs(current.yaw-45.f)<.2f);
    // Instant mode still snaps; invalid input never reuses a stale velocity.
    auto instant = solve(eye,start,target,.016f,0.f,motion);
    assert(instant.valid && std::fabs(instant.yaw-45.f)<.001f);
    assert(motion.pitch==0.f && motion.yaw==0.f);
    auto invalid = solve(eye,start,target,0.f,100.f,motion);
    assert(!invalid.valid);
    // Yaw wraps through +-180 without taking a long rotation.
    auto wrap = solve(eye,{0,179},{-.01745f,0,-1.f},.016f,150.f,motion);
    assert(wrap.valid && std::fabs(wrap.yaw_delta)<5.f);
}
