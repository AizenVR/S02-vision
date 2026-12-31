#include "../src/func/curtis_axis_core.hpp"
#include <cassert>
#include <cmath>
int main() {
    using namespace vision_curtis_axes;
    const Quaternion origin{0.f,0.f,0.f,1.f};
    const Pair both=plan(30.f,45.f,origin,origin,0.f);
    assert(both.valid && both.pitch.x > .25f && both.yaw.y > .38f);
    assert(std::fabs(both.pitch.y)<1.e-5f && std::fabs(both.yaw.x)<1.e-5f);
    assert(std::fabs(yaw_degrees(both.yaw)-45.f)<.01f);
    const Pair negative=plan(-40.f,-135.f,{0,0,0,-1},{0,0,0,-1},0);
    assert(negative.valid && negative.pitch.w<0.f && negative.yaw.w<0.f);
    assert(negative.pitch.x>0.f && negative.yaw.y>0.f);
    assert(!plan(90.f,0,origin,origin,0).valid);
    assert(!plan(15.f,0,{0.f,.2f,0.f,1.f},origin,0).valid);
    assert(!plan(15.f,0,origin,{.2f,0,0,1},0).valid);
    assert(!plan(15.f,0,origin,origin,25.f).valid);
    assert(!plan(NAN,0,origin,origin,0).valid);
    assert(!plan(0,INFINITY,origin,origin,0).valid);
}
