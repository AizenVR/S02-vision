#include "../src/func/curtis_auto_fire_zone.hpp"
#include "../src/func/trigger_logic.hpp"
#include "../src/func/anti_aim_plan.hpp"
#include <cassert>
#include <limits>
int main() {
    using curtis_auto_fire_zone::contains;
    assert(contains(100,100,100,200,100,100,true));
    assert(!contains(100,100,100,200,100,135,true));
    assert(contains(100,100,100,200,100,135,false));
    assert(!contains(100,100,100,200,110,140,false));
    assert(!contains(100,100,100,200,100,201,false));
    assert(!contains(std::numeric_limits<float>::quiet_NaN(),100,100,200,100,100,true));
    assert(!contains(100,200,100,100,100,150,false));
    trigger_logic::Tracker t{};
    assert(!t.update(1,10,20,1000,80,250));
    assert(!t.update(1,10,20,1050,80,250));
    assert(t.update(1,10,20,1080,80,250));
    assert(!t.update(1,10,20,1150,80,250));
    assert(!t.update(1,10,21,1200,80,250));
    assert(t.update(1,10,21,1330,80,250));
    t.reset();
    assert(!t.update(1,10,20,1400,80,250));
    anti_aim_plan::Settings s{};
    assert(anti_aim_plan::preview({0,0},0,s).valid);
    s.yaw_mode=99;
    assert(!anti_aim_plan::preview({0,0},0,s).valid);
}
