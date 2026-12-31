#include "../src/func/curtis_aim_math.hpp"
#include <cassert>
#include <cmath>
int main(){
    using namespace vision_curtis_aim;
    const vibehack_aim::Vec3 origin{0,0,0},target{1,0,1};
    const vibehack_aim::Angles current{0,179};
    auto x=vision_curtis_aim::solve(origin,current,{-0.01745f,0,-1.f},.016f,500.f);
    assert(x.valid && x.yaw_delta>0 && x.yaw_delta<1); // shortest-path wrap
    auto y=vision_curtis_aim::solve(origin,vibehack_aim::Angles{0,0},target,.016f,0.f);
    assert(y.valid && std::fabs(y.yaw-45.f)<.001f);
    auto z=vision_curtis_aim::solve(origin,vibehack_aim::Angles{0,0},target,.016f,300.f);
    assert(z.valid && z.yaw>0 && z.yaw<45.f);
    assert(!vision_curtis_aim::solve(origin,vibehack_aim::Angles{NAN,0},target,.016f,0).valid);
    assert(!vision_curtis_aim::solve(origin,vibehack_aim::Angles{0,0},origin,.016f,0).valid);
    assert(aim_fraction(100.f)==1.f);
}
