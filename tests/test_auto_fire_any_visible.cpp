#include "../src/func/curtis_auto_fire_visible.hpp"
#include "../src/func/trigger_logic.hpp"
#include "../src/func/anti_aim_plan.hpp"
#include <cassert>
#include <cmath>
#include <limits>

int main() {
    using namespace curtis_auto_fire_visible;
    Choice choice{};
    // The crosshair is intentionally absent from this contract.
    assert(!consider(choice, {2, 10.f, true, false}, 300.f)); // Behind a wall
    assert(!consider(choice, {3, 10.f, false, true}, 300.f)); // Off-screen
    assert(!consider(choice, {4, 500.f, true, true}, 300.f)); // Out of range
    assert(!consider(choice, {5, std::numeric_limits<float>::quiet_NaN(), true, true}, 300.f));
    assert(!consider(choice, {0, 10.f, true, true}, 300.f));
    assert(consider(choice, {42, 120.f, true, true}, 300.f));
    assert(choice.id == 42);
    assert(consider(choice, {17, 25.f, true, true}, 300.f));
    assert(choice.id == 17);
    assert(!consider(choice, {23, 40.f, true, true}, 300.f));
    assert(consider(choice, {15, 25.f, true, true}, 300.f));
    assert(choice.id == 15); // Deterministic tie break

    trigger_logic::Tracker trigger{};
    // An already visible target fires immediately, without an 80-ms gate.
    assert(trigger.update(100, 99, 15, 1000, 0.f, 250.f));
    assert(!trigger.update(100, 99, 15, 1100, 0.f, 250.f));
    assert(trigger.update(100, 99, 15, 1250, 0.f, 250.f));
    assert(!trigger.update(100, 99, 0, 1260, 0.f, 250.f));
    assert(!trigger.update(100, 99, 17, 1300, 0.f, 250.f));
    assert(trigger.update(100, 99, 17, 1500, 0.f, 250.f));
    trigger.reset();
    assert(trigger.update(100, 99, 15, 2000, 0.f, 250.f));

    anti_aim_plan::Settings settings{};
    settings.yaw_mode = 2; // camera-only spin
    settings.pitch_mode = 0;
    settings.yaw_offset = 0.f;
    settings.spin_speed = 360.f;
    const auto a = anti_aim_plan::preview({0.f, 0.f}, 0.0, settings);
    const auto b = anti_aim_plan::preview({0.f, 0.f}, 250.0, settings);
    const auto c = anti_aim_plan::preview({0.f, 0.f}, 500.0, settings);
    assert(a.valid && b.valid && c.valid);
    assert(std::fabs(a.angles.yaw) < 0.01f);
    assert(std::fabs(b.angles.yaw - 90.f) < 0.01f);
    assert(std::fabs(std::fabs(c.angles.yaw) - 180.f) < 0.01f);
}
