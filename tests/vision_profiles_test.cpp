#include "../src/ui/profile_store.hpp"
#include <cassert>
#include <cmath>
#include <string>

int main() {
    using namespace ui::profile_store;
    const auto current = snapshot("VisionTest");
    assert(current.size() < 140);
    assert(validate(current, "VisionTest"));
    const auto encoded = json_encode(current);
    Document decoded;
    assert(Reader(encoded).parse(decoded));
    assert(validate(decoded, "VisionTest"));
    assert(decoded.count("aim.control_mode") == 0);
    assert(decoded.count("aim.smooth") == 0);
    assert(decoded.count("aim.smooth_ms") == 1);
    assert(decoded.count("aim.target_bone") == 1);
    assert(decoded.count("aim.target_bone_mask") == 1);
    assert(decoded.count("esp.name") == 0);
    assert(decoded.count("recoil.no_recoil") == 1);
    assert(decoded.count("aim.require_bone") == 1);
    assert(decoded.count("esp.china_hat") == 1);
    assert(decoded.count("esp.target_highlight") == 1);
    assert(decoded.count("esp.crosshair_sniper") == 0);
    assert(decoded.count("world.dropped_weapons") == 0);
    assert(decoded.count("world.show_icons") == 0);
    assert(decoded.count("world.icon_scale") == 0);
    assert(decoded.count("world.max_distance") == 0);
    assert(decoded.count("world.weapon_color") == 0);
    assert(decoded.count("world.bomb_timer") == 1);
    assert(decoded.count("rage.auto_fire") == 0);
    assert(decoded.count("rage.camera_anti_aim") == 0);

    auto legacy = decoded;
    legacy.erase("aim.smooth_ms");
    legacy.erase("aim.target_bone");
    legacy.erase("aim.target_bone_mask");
    legacy.erase("aim.require_bone");
    legacy["aim.smooth"] = Value::num(5.0);
    legacy["aim.control_mode"] = Value::num(1.0);
    legacy["aim.max_step"] = Value::num(90.0);
    legacy["aim.deadzone"] = Value::num(0.0);
    legacy.erase("esp.china_hat");
    legacy["esp.name"] = Value::flag(true); // Older profiles may still carry this unused key.
    legacy.erase("recoil.no_recoil");
    legacy.erase("esp.target_highlight");
    legacy.erase("esp.hat_color");
    legacy.erase("esp.hat_radius");
    legacy.erase("esp.crosshair_outline");
    legacy["esp.crosshair_sniper"] = Value::flag(true);
    legacy["world.dropped_weapons"] = Value::flag(true);
    legacy["world.show_icons"] = Value::flag(true);
    legacy["world.max_distance"] = Value::num(190.0);
    legacy["world.icon_scale"] = Value::num(2.0);
    legacy["rage.auto_fire"] = Value::flag(true);
    legacy["rage.camera_anti_aim"] = Value::flag(true);
    assert(validate(legacy, "VisionTest"));
    cfg::trigger::enabled = true;
    cfg::exploits::anti_aim = true;
    cfg::aim::smooth_ms = 100.f;
    cfg::aim::bone = 3;
    cfg::aim::bone_mask = 8;
    cfg::aim::require_bone = true;
    cfg::esp::china_hat = true;
    cfg::skins::enabled = true;
    cfg::recoil::no_recoil = true;
    apply_document(legacy);
    assert(!cfg::trigger::enabled);
    assert(!cfg::exploits::anti_aim);
    assert(std::fabs(cfg::aim::smooth_ms - 90.f) < 0.01f);
    assert(!cfg::esp::china_hat && !cfg::skins::enabled);
    assert(!cfg::recoil::no_recoil);
    assert(cfg::aim::bone == 0 && cfg::aim::bone_mask == 1 && !cfg::aim::require_bone);

    cfg::aim::smooth_ms = 175.f;
    cfg::aim::bone = 2;
    cfg::aim::bone_mask = 12;
    cfg::aim::require_bone = true;
    const auto native = snapshot("VisionTest");
    assert(validate(native, "VisionTest"));
    cfg::aim::smooth_ms = 25.f;
    cfg::aim::bone = 0;
    cfg::aim::bone_mask = 1;
    cfg::aim::require_bone = false;
    apply_document(native);
    assert(std::fabs(cfg::aim::smooth_ms - 175.f) < 0.01f);
    assert(cfg::aim::bone == 2 && cfg::aim::bone_mask == 12 && !cfg::aim::require_bone);
    cfg::aim::reset();
    return 0;
}
