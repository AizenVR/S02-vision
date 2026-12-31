#include "../src/func/feature_consumers.hpp"
#include <cassert>
#include <cmath>
int main() {
    using namespace vision_feature_consumers;
    assert(!needs_live_roster(false,false,false));
    assert(needs_live_roster(false,true,false));
    assert(needs_live_roster(false,false,true)); // Chams independent from Aim
    assert(needs_live_roster(true,false,false));
    assert(needs_fast_snapshots(false,true));
    assert(!needs_fast_snapshots(false,false));
    assert(needs_rig(false,false,true,false,false));
    assert(needs_rig(false,false,true,false,true));
    assert(!needs_rig(false,false,false,false,false));
    assert(needs_rig(false,false,false,true,false));
    assert(!needs_rig(false,false,false,true,true));
    assert(visible_range(20.f,180.f,true)==180.f);
    assert(visible_range(300.f,80.f,true)==300.f);
    assert(visible_range(20.f,180.f,false)==20.f);
    assert(visible_range(NAN,180.f,true)==0.f);
}
