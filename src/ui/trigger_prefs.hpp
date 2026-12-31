#pragma once
#include "cfg.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <unistd.h>

namespace ui::trigger_prefs {
struct Option { const char* key; float* value; float minimum, maximum; };
inline auto options() {
    return std::array<Option, 1>{{
        {"confirm_ms", &cfg::trigger::confirm_ms, 0.f, 500.f}
    }};
}
inline std::string active_file() {
    const char* dir = std::getenv("ALCHEAT_ASSETS");
    return dir && *dir ? std::string(dir) + "/trigger_style.cfg" : std::string();
}
inline std::string serialize() {
    std::string out = "AL_TRIGGER_STYLE_1\n";
    char row[96];
    for (auto e : options()) {
        std::snprintf(row,sizeof(row),"%s=%.6f\n",e.key,*e.value);
        out += row;
    }
    // The on/off state is deliberately never written.
    return out;
}
inline bool save(const std::string& path) {
    if (path.empty()) return false;
    const std::string tmp = path + ".tmp";
    const int fd = ::open(tmp.c_str(), O_CREAT|O_WRONLY|O_TRUNC, 0600);
    if (fd < 0) return false;
    const std::string data = serialize();
    size_t i = 0;
    while (i < data.size()) {
        const ssize_t n = ::write(fd,data.data()+i,data.size()-i);
        if (n <= 0) {::close(fd); ::unlink(tmp.c_str());return false;}
        i += size_t(n);
    }
    if (::close(fd) != 0 || ::rename(tmp.c_str(),path.c_str()) != 0) {
        ::unlink(tmp.c_str()); return false;
    }
    return true;
}
inline bool load(const std::string& path) {
    cfg::trigger::reset(); // Hidden tuning never comes back from old settings.
    if (path.empty()) return false;
    FILE* f = std::fopen(path.c_str(),"r");
    if (!f) return false;
    char row[128];
    if (!std::fgets(row,sizeof(row),f) || std::strcmp(row,"AL_TRIGGER_STYLE_1\n") != 0) {
        std::fclose(f); return false;
    }
    while (std::fgets(row,sizeof(row),f)) {
        char* eq = std::strchr(row,'=');
        if (!eq) continue;
        *eq = '\0';
        for (auto e : options()) if (std::strcmp(e.key,row) == 0) {
            char* end = nullptr;
            const float v = std::strtof(eq+1,&end);
            if (end != eq+1 && std::isfinite(v)) *e.value = std::clamp(v,e.minimum,e.maximum);
        }
    }
    std::fclose(f);
    return true;
}
} // namespace ui::trigger_prefs
