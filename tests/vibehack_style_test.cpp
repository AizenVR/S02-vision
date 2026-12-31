#include "../src/ui/aim_prefs.hpp"
#include <cassert>
#include <cstdio>
#include <string>
#include <unistd.h>

int main() {
    char path[] = "/tmp/vision_aim_style_XXXXXX";
    int fd = ::mkstemp(path);
    assert(fd >= 0);
    ::close(fd);

    cfg::aim::bone = 3;
    cfg::aim::bone_mask = 12;
    cfg::aim::require_bone = true;
    cfg::aim::target_mode = 2;
    assert(ui::aim_prefs::save(path));
    cfg::aim::bone = 0;
    cfg::aim::bone_mask = 1;
    cfg::aim::require_bone = false;
    cfg::aim::target_mode = 0;
    assert(ui::aim_prefs::load(path));
    assert(cfg::aim::bone == 2 && cfg::aim::bone_mask == 12);
    assert(!cfg::aim::require_bone);
    assert(cfg::aim::target_mode == 0);

    FILE* legacy = std::fopen(path, "w");
    assert(legacy);
    assert(std::fputs("AL_AIM_STYLE_1\nfov=30\ntarget_mode=1\n", legacy) >= 0);
    assert(std::fclose(legacy) == 0);
    assert(ui::aim_prefs::load(path));
    assert(cfg::aim::bone == 0 && cfg::aim::bone_mask == 1);
    assert(!cfg::aim::require_bone);
    assert(cfg::aim::target_mode == 0);
    std::remove(path);
    return 0;
}
