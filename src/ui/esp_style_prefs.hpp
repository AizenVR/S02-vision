#pragma once
// Stores only local presentation preferences. No session or device data.
#include "cfg.hpp"
#include "theme/theme.hpp"
#include <array>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace ui::esp_style_prefs {
struct F { const char* key; float* value; float low; float high; };
struct I { const char* key; int* value; int low; int high; };
struct B { const char* key; bool* value; };
struct C { const char* key; ImVec4* value; };

inline auto floats() {
    return std::array<F, 43>{{
        {"hat_radius",&cfg::esp::hat_radius,.18f,.46f},
        {"opacity",&cfg::esp_style::opacity,0.1f,1.f},
        {"radar_size",&cfg::radar::size,96.f,250.f},
        {"radar_range",&cfg::radar::range,15.f,250.f},
        {"rain_opacity",&cfg::ambient::rain_opacity,0.05f,1.f},
        {"snow_opacity",&cfg::ambient::snow_opacity,0.05f,1.f},
        {"box_rounding",&cfg::esp::box_rounding,0.f,24.f},
        {"cinematic_darkness",&cfg::cinematic::darkness,0.f,75.f},
        {"cinematic_vignette_strength",&cfg::cinematic::edge_strength,0.f,85.f},
        {"crosshair_size",&cfg::crosshair::size,2.f,30.f},
        {"crosshair_gap",&cfg::crosshair::gap,0.f,16.f},
        {"crosshair_width",&cfg::crosshair::width,.5f,4.f},
        {"max_dist",&cfg::esp::max_dist,30.f,600.f},
        {"box_thickness",&cfg::esp_style::box_thickness,0.6f,5.f},
        {"corner_ratio",&cfg::esp_style::corner_ratio,0.12f,0.48f},
        {"health_width",&cfg::esp_style::health_width,2.f,10.f},
        {"health_gap",&cfg::esp_style::health_gap,3.f,18.f},
        {"distance_scale",&cfg::esp_style::distance_scale,0.6f,2.5f},
        {"icon_scale",&cfg::esp_style::icon_scale,0.5f,2.f},
        {"snapline_thickness",&cfg::esp_style::snapline_thickness,0.6f,5.f},
        {"head_dot_scale",&cfg::esp_style::head_dot_scale,0.5f,2.5f},
        {"target_line_thickness",&cfg::esp_style::target_line_thickness,0.6f,5.f},
        {"glow_size",&cfg::esp_extra::glow_size,2.f,22.f},
        {"glow_alpha",&cfg::esp_extra::glow_alpha,0.05f,0.9f},
        {"arrow_radius",&cfg::esp::arrow_radius,25.f,48.f},
        {"joint_radius",&cfg::esp::joint_radius,1.f,6.f},
        {"box_3d_width",&cfg::esp::box_3d_width,0.5f,4.f},
        {"box_pos_x",&cfg::esp_style::box_pos.x,-3.f,3.f},
        {"box_pos_y",&cfg::esp_style::box_pos.y,-3.f,3.f},
        {"health_pos_x",&cfg::esp_style::health_pos.x,-3.f,3.f},
        {"health_pos_y",&cfg::esp_style::health_pos.y,-3.f,3.f},
        {"distance_pos_x",&cfg::esp_style::distance_pos.x,-3.f,3.f},
        {"distance_pos_y",&cfg::esp_style::distance_pos.y,-3.f,3.f},
        {"weapon_pos_x",&cfg::esp_style::weapon_pos.x,-3.f,3.f},
        {"weapon_pos_y",&cfg::esp_style::weapon_pos.y,-3.f,3.f},
        {"bomber_pos_x",&cfg::esp_style::bomber_pos.x,-3.f,3.f},
        {"bomber_pos_y",&cfg::esp_style::bomber_pos.y,-3.f,3.f},
        {"head_dot_pos_x",&cfg::esp_style::head_dot_pos.x,-3.f,3.f},
        {"head_dot_pos_y",&cfg::esp_style::head_dot_pos.y,-3.f,3.f},
        {"snapline_pos_x",&cfg::esp_style::snapline_pos.x,-3.f,3.f},
        {"snapline_pos_y",&cfg::esp_style::snapline_pos.y,-3.f,3.f},
        {"target_line_pos_x",&cfg::esp_style::target_line_pos.x,-3.f,3.f},
        {"target_line_pos_y",&cfg::esp_style::target_line_pos.y,-3.f,3.f},
    }};
}
inline auto ints() {
    return std::array<I, 5>{{
        {"box_type", &cfg::esp::box_type,0,2},
        {"line_origin", &cfg::esp::line_origin,0,2},
        {"radar_style", &cfg::radar::style,0,2},
        {"rain_count", &cfg::ambient::rain_count,8,128},
        {"snow_count", &cfg::ambient::snow_count,8,128}
    }};
}
// Only appearance flags are persisted. Active ESP toggles are session-only.
inline auto flags() {
    return std::array<B, 13>{{
        {"crosshair_outline", &cfg::crosshair::outline},
        {"health_gradient", &cfg::esp_style::health_gradient},
        {"gradient", &cfg::esp_extra::gradient},
        {"glow", &cfg::esp_extra::glow},
        {"health_loss_trail", &cfg::esp_style::health_loss_trail},
        {"cinematic_night", &cfg::cinematic::night},
        {"cinematic_vignette", &cfg::cinematic::vignette},
        {"hud_fps", &cfg::hud::fps},
        {"crosshair", &cfg::crosshair::enabled},
        {"crosshair_dot", &cfg::crosshair::dot},
        {"radar_enabled", &cfg::radar::enabled},
        {"ambient_rain", &cfg::ambient::rain},
        {"ambient_snow", &cfg::ambient::snow}
    }};
}
inline auto colors() {
    return std::array<C, 17>{{
        {"theme_accent",&ui::clr::accent},
        {"hat_color",&cfg::esp::hat_col},
        {"box_col",&cfg::esp::box_col},
        {"health_col",&cfg::esp::health_col}, {"distance_col",&cfg::esp::distance_col},
        {"weapon_col",&cfg::esp::weapon_col}, {"target_line_col",&cfg::esp::target_line_col},
        {"grad_near",&cfg::esp_extra::grad_near}, {"grad_far",&cfg::esp_extra::grad_far},
        {"snapline_col",&cfg::esp_style::snapline_col},
        {"head_dot_col",&cfg::esp_style::head_dot_col},
        {"box_3d_col",&cfg::esp::box_3d_col},
        {"arrow_col",&cfg::esp::arrow_col},
        {"joint_col",&cfg::esp::joint_col},
        {"cinematic_tint",&cfg::cinematic::tint},
        {"crosshair_color",&cfg::crosshair::color},
        {"damage_color",&cfg::esp::damage_col}
    }};
}
inline std::string active_file() {
    const char* dir = std::getenv("ALCHEAT_ASSETS");
    if (!dir || !*dir) return {};
    return std::string(dir) + "/esp_style.cfg";
}
inline std::string serialize() {
    std::string out="AL_ESP_STYLE_1\n";
    char v[192];
    for (const auto& e : floats()) {
        std::snprintf(v,sizeof(v),"%s=%.6f\n",e.key,*e.value); out+=v;
    }
    for (const auto& e : ints()) {
        std::snprintf(v,sizeof(v),"%s=%d\n",e.key,*e.value); out+=v;
    }
    for (const auto& e : flags()) {
        std::snprintf(v,sizeof(v),"%s=%d\n",e.key,*e.value ? 1:0); out+=v;
    }
    for (const auto& e : colors()) {
        const ImVec4& c=*e.value;
        std::snprintf(v,sizeof(v),"%s=%.6f %.6f %.6f %.6f\n",e.key,c.x,c.y,c.z,c.w); out+=v;
    }
    return out;
}
inline bool save(const std::string& path) {
    if (path.empty()) return false;
    const std::string temp=path+".tmp";
    const int fd=::open(temp.c_str(),O_WRONLY|O_CREAT|O_TRUNC,0600);
    if (fd<0) return false;
    const std::string contents=serialize();
    size_t i=0;
    while (i<contents.size()) {
        const ssize_t n=::write(fd,contents.data()+i,contents.size()-i);
        if (n<=0) { ::close(fd); ::unlink(temp.c_str()); return false; }
        i+=size_t(n);
    }
    if (::close(fd)!=0) { ::unlink(temp.c_str()); return false; }
    if (::rename(temp.c_str(),path.c_str())!=0) { ::unlink(temp.c_str()); return false; }
    return true;
}
inline bool trailing_space_only(const char* p) {
    while (*p && std::isspace(static_cast<unsigned char>(*p))) ++p;
    return *p == '\0';
}
inline bool load(const std::string& path) {
    if (path.empty()) return false;
    FILE* file=std::fopen(path.c_str(),"r");
    if (!file) return false;
    char buf[256]{};
    bool valid_header=std::fgets(buf,sizeof(buf),file) && std::strcmp(buf,"AL_ESP_STYLE_1\n")==0;
    if (!valid_header) { std::fclose(file); return false; }
    // Do not restore old activation keys from previous versions.
    cfg::esp::disable_all();
    while (std::fgets(buf,sizeof(buf),file)) {
        // Do not parse fragments of an oversized setting as separate records.
        if (!std::strchr(buf, '\n') && !std::feof(file)) {
            int c;
            do { c = std::fgetc(file); } while (c != '\n' && c != EOF);
            continue;
        }
        char* eq=std::strchr(buf,'=');
        if (!eq) continue;
        *eq='\0'; const char* key=buf; const char* val=eq+1;
        for (auto e : floats()) if (std::strcmp(e.key,key)==0) {
            char* end=nullptr;
            float x=std::strtof(val,&end);
            if (end!=val && trailing_space_only(end) && std::isfinite(x)) *e.value=std::clamp(x,e.low,e.high);
        }
        for (auto e : ints()) if (std::strcmp(e.key,key)==0) {
            char* end=nullptr;
            errno=0;
            long x=std::strtol(val,&end,10);
            if (end!=val && errno!=ERANGE && trailing_space_only(end)) *e.value=int(std::clamp(x,long(e.low),long(e.high)));
        }
        for (auto e : flags()) if (std::strcmp(e.key,key)==0) {
            if ((val[0]=='0' || val[0]=='1') && trailing_space_only(val+1)) *e.value=(val[0]=='1');
        }
        for (auto e : colors()) if (std::strcmp(e.key,key)==0) {
            ImVec4 c{};
            int used=0;
            if (std::sscanf(val,"%f %f %f %f%n",&c.x,&c.y,&c.z,&c.w,&used)==4 &&
                trailing_space_only(val+used) &&
                std::isfinite(c.x) && std::isfinite(c.y) && std::isfinite(c.z) && std::isfinite(c.w)) {
                *e.value=ImVec4(std::clamp(c.x,0.f,1.f),std::clamp(c.y,0.f,1.f),
                                std::clamp(c.z,0.f,1.f),std::clamp(c.w,0.f,1.f));
            }
        }
    }
    const bool ok = !std::ferror(file);
    std::fclose(file);
    return ok;
}
} // namespace ui::esp_style_prefs
