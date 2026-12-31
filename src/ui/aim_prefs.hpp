#pragma once
// Aimbot UI preferences only. No game-process addresses, tokens or personal data.
#include "cfg.hpp"
#include "../func/aim_multi_bone.hpp"
#include "../func/aim_simple_controls.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace ui::aim_prefs {
struct F { const char* name; float* value; float lo; float hi; };

// Keep the persisted surface in sync with the controls that are actually
// exposed. Older configuration keys are ignored on load, not re-enabled.
inline auto floats() {
    return std::array<F, 5>{{
        {"fov", &cfg::aim::fov, 1.f, 85.f},
        {"max_dist", &cfg::aim::max_dist, 1.f, 600.f},
        {"smooth_ms", &cfg::aim::smooth_ms, 0.f, aim_simple_controls::kMaxSmoothingMs},
        {"fov_thickness", &cfg::aim::fov_thickness, 0.5f, 5.f},
        {"fov_alpha", &cfg::aim::fov_col.w, 0.f, 1.f}
    }};
}
// Activation toggles start OFF through cfg's process defaults. Loading a
// style file must never disable controls explicitly enabled in this session.
// Old `enabled=1` keys are ignored: they do not activate features implicitly.
inline void fixed_internal_defaults() {
    cfg::aim::sticky_target = true;
    cfg::aim::require_bone = false;
    cfg::aim::bone = 0;
    cfg::aim::bone_mask = 1;
    cfg::aim::target_mode = 0;
    cfg::aim::fire_check = false;
}
inline std::string active_file() {
    const char* dir = std::getenv("ALCHEAT_ASSETS");
    return (dir && *dir) ? std::string(dir) + "/aim_style.cfg" : std::string();
}
inline std::string serialize() {
    std::string result = "AL_AIM_STYLE_1\n";
    char buf[192];
    for (const auto& e : floats()) {
        std::snprintf(buf, sizeof(buf), "%s=%.6f\n", e.name, *e.value);
        result += buf;
    }
    // Persist the selected body part and strict-bone preference, never activation.
    std::snprintf(buf, sizeof(buf), "target_bone=%d\n",
                  aim_multi_bone::first(cfg::aim::bone_mask));
    result += buf;
    std::snprintf(buf, sizeof(buf), "target_bone_mask=%d\n",
                  aim_multi_bone::sanitize(cfg::aim::bone_mask));
    result += buf;
    std::snprintf(buf, sizeof(buf), "require_bone=%d\n", cfg::aim::require_bone ? 1 : 0);
    result += buf;
    // Persist target order, never the activation toggles.
    std::snprintf(buf, sizeof(buf), "target_mode=%d\n",
                  std::clamp(cfg::aim::target_mode, 0, 2));
    result += buf;
    const auto& c = cfg::aim::fov_col;
    std::snprintf(buf, sizeof(buf), "fov_color=%.6f %.6f %.6f\n", c.x, c.y, c.z);
    result += buf;
    std::snprintf(buf, sizeof(buf), "silent_fov=%.6f\n", cfg::silent::fov);
    result += buf;
    std::snprintf(buf, sizeof(buf), "silent_max_dist=%.6f\n", cfg::silent::max_dist);
    result += buf;
    std::snprintf(buf, sizeof(buf), "silent_bone_mask=%d\n", aim_multi_bone::sanitize(cfg::silent::bone_mask));
    result += buf;
    std::snprintf(buf, sizeof(buf), "silent_visible_check=%d\n", cfg::silent::visible_check ? 1 : 0);
    result += buf;
    return result;
}
inline bool save(const std::string& path) {
    if (path.empty()) return false;
    const std::string tmp = path + ".tmp";
    const int fd = ::open(tmp.c_str(), O_CREAT | O_WRONLY | O_TRUNC, 0600);
    if (fd < 0) return false;
    const std::string content = serialize();
    size_t pos = 0;
    while (pos < content.size()) {
        const ssize_t n = ::write(fd, content.data() + pos, content.size() - pos);
        if (n <= 0) { ::close(fd); ::unlink(tmp.c_str()); return false; }
        pos += static_cast<size_t>(n);
    }
    if (::close(fd) != 0 || ::rename(tmp.c_str(), path.c_str()) != 0) {
        ::unlink(tmp.c_str()); return false;
    }
    return true;
}
inline bool load(const std::string& path) {
    if (path.empty()) return false;
    FILE* in = std::fopen(path.c_str(), "r");
    if (!in) return false;
    char buf[256]{};
    if (!std::fgets(buf, sizeof(buf), in) || std::strcmp(buf, "AL_AIM_STYLE_1\n") != 0) {
        std::fclose(in); return false;
    }
    fixed_internal_defaults();
    float legacy_smooth = 0.f;
    bool have_legacy_smooth = false, have_smooth_ms = false, have_bone_mask = false;
    while (std::fgets(buf, sizeof(buf), in)) {
        char* eq = std::strchr(buf, '=');
        if (!eq) continue;
        *eq = 0;
        const char* key = buf;
        const char* value = eq + 1;
        for (const auto& e : floats()) {
            if (std::strcmp(e.name, key) != 0) continue;
            char* end = nullptr;
            float x = std::strtof(value, &end);
            if (end != value && std::isfinite(x)) {
                *e.value = std::clamp(x, e.lo, e.hi);
                if (std::strcmp(key, "smooth_ms") == 0) have_smooth_ms = true;
            }
        }
        if (std::strcmp(key, "smooth") == 0 ||
            std::strcmp(key, "smooth_yaw") == 0) {
            char* end = nullptr;
            const float value_f = std::strtof(value, &end);
            if (end != value && std::isfinite(value_f) &&
                (*end == '\n' || *end == '\r' || *end == '\0')) {
                legacy_smooth = std::clamp(value_f, 1.f, 30.f);
                have_legacy_smooth = true;
            }
        }
        if (std::strcmp(key, "target_bone") == 0 ||
            std::strcmp(key, "require_bone") == 0) {
            char* end = nullptr;
            const long selected = std::strtol(value, &end, 10);
            if (end != value && (*end == '\n' || *end == '\r' || *end == '\0')) {
                if (std::strcmp(key, "target_bone") == 0)
                    cfg::aim::bone = static_cast<int>(std::clamp(selected, 0L, 3L));
                else
                    cfg::aim::require_bone = selected == 1;
            }
        }
        if (std::strcmp(key, "target_bone_mask") == 0) {
            char* end = nullptr;
            const long mask = std::strtol(value, &end, 10);
            if (end != value && (*end == '\n' || *end == '\r' || *end == '\0') &&
                mask >= 1 && mask <= aim_multi_bone::kAll) {
                cfg::aim::bone_mask = static_cast<int>(mask);
                have_bone_mask = true;
            }
        }
        if (std::strcmp(key, "target_mode") == 0) {
            char* end = nullptr;
            const long mode = std::strtol(value, &end, 10);
            if (end != value && (*end == '\n' || *end == '\r' || *end == '\0'))
                cfg::aim::target_mode = static_cast<int>(std::clamp(mode, 0L, 2L));
        }
        if (std::strcmp(key, "silent_fov") == 0 ||
            std::strcmp(key, "silent_max_dist") == 0) {
            char* end=nullptr;
            const float number=std::strtof(value,&end);
            if (end!=value && std::isfinite(number)) {
                if (std::strcmp(key,"silent_fov")==0)
                    cfg::silent::fov=std::clamp(number,1.f,85.f);
                else cfg::silent::max_dist=std::clamp(number,1.f,600.f);
            }
        }
        if (std::strcmp(key,"silent_bone_mask")==0) {
            char* end=nullptr;
            const long mask=std::strtol(value,&end,10);
            if (end!=value && mask>0 && mask<=aim_multi_bone::kAll)
                cfg::silent::bone_mask=static_cast<int>(mask);
        }
        if (std::strcmp(key,"silent_visible_check")==0) {
            char* end=nullptr;
            const long enabled=std::strtol(value,&end,10);
            if (end!=value && (enabled==0 || enabled==1))
                cfg::silent::visible_check=enabled==1;
        }
        if (std::strcmp(key, "fov_color") == 0) {
            float r=0.f, g=0.f, b=0.f;
            if (std::sscanf(value, "%f %f %f", &r, &g, &b) == 3 &&
                std::isfinite(r) && std::isfinite(g) && std::isfinite(b)) {
                cfg::aim::fov_col.x = std::clamp(r,0.f,1.f);
                cfg::aim::fov_col.y = std::clamp(g,0.f,1.f);
                cfg::aim::fov_col.z = std::clamp(b,0.f,1.f);
            }
        }
    }
    std::fclose(in);
    if (!have_bone_mask) cfg::aim::bone_mask = 1 << cfg::aim::bone;
    cfg::aim::bone = aim_multi_bone::first(cfg::aim::bone_mask);
    if (!have_smooth_ms && have_legacy_smooth)
        cfg::aim::smooth_ms = std::clamp(legacy_smooth * 18.f, 0.f, 500.f);
    aim_simple_controls::normalize();
    return true;
}
} // namespace ui::aim_prefs
