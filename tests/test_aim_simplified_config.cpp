#include "../src/func/aim_simple_controls.hpp"
#include "../src/ui/aim_prefs.hpp"
#include "../src/func/aim_multi_bone.hpp"
#include <cassert>
#include <cmath>
int main() {
    cfg::aim::fire_check = true;
    cfg::aim::require_bone = true;
    cfg::aim::sticky_target = false;
    cfg::aim::target_mode = 2;
    cfg::aim::smooth_ms = 500.f;
    cfg::aim::bone_mask = 12;
    aim_simple_controls::normalize();
    assert(cfg::aim::fire_check && !cfg::aim::require_bone);
    assert(cfg::aim::sticky_target && cfg::aim::target_mode == 0);
    assert(cfg::aim::smooth_ms == 200.f);
    assert(cfg::aim::bone_mask == 12 && cfg::aim::bone == 2);
    cfg::aim::bone_mask = 0;
    cfg::aim::smooth_ms = NAN;
    aim_simple_controls::normalize();
    assert(cfg::aim::bone_mask == 1 && cfg::aim::bone == 0);
    assert(cfg::aim::smooth_ms == 100.f);
    assert(aim_multi_bone::selected(1,0));
}
