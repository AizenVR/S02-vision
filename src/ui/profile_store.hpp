#pragma once
// Named configuration snapshots; no passwords required in the UI.
// Encryption key is generated on this device and stored outside the profile directory.
#include "cfg.hpp"
#include "aim_prefs.hpp"
#include "../func/aim_simple_controls.hpp"
#include "esp_style_prefs.hpp"
#include "profile_crypto.hpp"
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <map>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#include <utility>

namespace ui::profile_store {
static constexpr const char* kFormat = "AIZEN_PROFILE_1";
static constexpr const char* kEnvelopeFormat = "AIZEN_DEVICE_ENCRYPTED_3";
static constexpr const char* kLegacyEnvelopeFormat = "AIZEN_ENCRYPTED_2";
static constexpr size_t kMaxFile = 64 * 1024;

// Active selection is session-only. The profile directory contains JSON files only.
inline std::string& active_profile() { static std::string name; return name; }

inline bool same_name_folded(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i=0; i<a.size(); ++i) {
        unsigned char x=static_cast<unsigned char>(a[i]);
        unsigned char y=static_cast<unsigned char>(b[i]);
        if (x>='A' && x<='Z') x=static_cast<unsigned char>(x+('a'-'A'));
        if (y>='A' && y<='Z') y=static_cast<unsigned char>(y+('a'-'A'));
        if (x!=y) return false;
    }
    return true;
}


inline std::string directory() {
    // The override is for host tests or an explicitly chosen writable location.
    const char* alternative = std::getenv("AL_PROFILE_DIR");
    if (!alternative || !*alternative) alternative = std::getenv("AIZEN_PROFILE_DIR");
    return alternative && *alternative ? std::string(alternative) : "/sdcard/VISION-Configs";
}

// A random, private key is generated once for the installation. Nothing is
// embedded in the executable or stored alongside the individual JSON profiles.
// Back up this key alongside the profiles if they must survive device migration.
inline std::string key_path() {
    const char* override_path = std::getenv("AIZEN_PROFILE_KEY_FILE");
    return override_path && *override_path ? override_path : "/data/local/tmp/.aizen_profiles.key";
}
inline bool device_password(std::string& result) {
    result.clear();
    const std::string path=key_path();
    uint8_t secret[32]{};
    auto read_secret=[&]() -> bool {
        const int fd=::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
        if (fd<0) return false;
        struct stat st{};
        bool ok=::fstat(fd,&st)==0 && S_ISREG(st.st_mode) && st.st_size==32 &&
                (st.st_mode & 0077)==0;
        size_t used=0;
        while (ok && used<sizeof(secret)) {
            const ssize_t n=::read(fd, secret+used, sizeof(secret)-used);
            if(n<0 && errno==EINTR) continue;
            if(n<=0) { ok=false; break; }
            used+=static_cast<size_t>(n);
        }
        if(::close(fd)!=0) ok=false;
        return ok && used==sizeof(secret);
    };
    if (!read_secret()) {
        // An existing but unreadable/invalid key must NOT be replaced: that
        // would silently make previously saved encrypted profiles unusable.
        struct stat exists{};
        if (::lstat(path.c_str(), &exists)==0 || errno!=ENOENT) return false;
        if (!profile_crypto::random_bytes(secret,sizeof(secret))) return false;
        const int fd=::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
        if(fd<0) {
            profile_crypto::wipe(secret,sizeof(secret));
            return false;
        }
        size_t used=0;
        bool ok=(::fchmod(fd,0600)==0);
        while(ok && used<sizeof(secret)) {
            const ssize_t n=::write(fd,secret+used,sizeof(secret)-used);
            if(n<0 && errno==EINTR) continue;
            if(n<=0) {ok=false;break;}
            used+=static_cast<size_t>(n);
        }
        if(ok && ::fsync(fd)!=0) ok=false;
        if(::close(fd)!=0) ok=false;
        if(!ok) {
            ::unlink(path.c_str());
            profile_crypto::wipe(secret,sizeof(secret));
            return false;
        }
    }
    static constexpr char hex[]="0123456789abcdef";
    result.reserve(sizeof(secret)*2);
    for(uint8_t b:secret) { result+=hex[b >> 4]; result+=hex[b & 15]; }
    profile_crypto::wipe(secret,sizeof(secret));
    return true;
}

inline bool valid_name(const std::string& name) {
    if (name.empty() || name.size() > 48 || name.front() == ' ' || name.back() == ' ') return false;
    for (unsigned char c : name) {
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
            (c >= 'a' && c <= 'z') || c == '_' || c == '-' || c == ' ' || c >= 128)
            continue;
        return false;
    }
    return true;
}

inline std::string file_path(const std::string& name) {
    return valid_name(name) ? directory() + "/" + name + ".json" : std::string();
}

inline bool ensure_directory() {
    const std::string path = directory();
    if (::mkdir(path.c_str(), 0700) != 0 && errno != EEXIST) return false;
    struct stat st{};
    if (::lstat(path.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) return false;
    // Migration from the previous format: remove only our obsolete selection marker.
    const std::string old_marker = path + "/selected.txt";
    struct stat old{};
    if (::lstat(old_marker.c_str(), &old) == 0 && S_ISREG(old.st_mode))
        ::unlink(old_marker.c_str());
    return true;
}

inline bool read_file(const std::string& path, std::string& output) {
    output.clear();
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return false;
    struct stat st{};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0 ||
        static_cast<size_t>(st.st_size) > kMaxFile) { ::close(fd); return false; }
    char block[4096];
    for (;;) {
        const ssize_t n = ::read(fd, block, sizeof(block));
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 || output.size() + static_cast<size_t>(n) > kMaxFile) {
            ::close(fd); output.clear(); return false;
        }
        if (n == 0) break;
        output.append(block, static_cast<size_t>(n));
    }
    ::close(fd);
    return true;
}

inline bool name_taken(const std::string& candidate) {
    if (!valid_name(candidate)) return false;
    DIR* dir=::opendir(directory().c_str());
    if (!dir) return false;
    bool found=false;
    while (const dirent* entry=::readdir(dir)) {
        const std::string filename(entry->d_name);
        if (filename.size() <= 5 || filename.compare(filename.size()-5,5,".json") != 0) continue;
        const std::string actual=filename.substr(0, filename.size()-5);
        if (!valid_name(actual) || !same_name_folded(actual,candidate)) continue;
        struct stat st{};
        if (::lstat(file_path(actual).c_str(), &st) == 0 && S_ISREG(st.st_mode)) {
            found=true;break;
        }
    }
    ::closedir(dir);
    return found;
}

inline bool write_file(const std::string& path, const std::string& payload, bool replace) {
    if (payload.size() > kMaxFile || !ensure_directory()) return false;
    // New temporary file per operation; open with O_EXCL to avoid following links.
    const std::string tmp_template = directory() + "/.profile_tmp_XXXXXX";
    std::vector<char> tmp(tmp_template.begin(), tmp_template.end());
    tmp.push_back('\0');
    const int fd = ::mkstemp(tmp.data());
    if (fd < 0) return false;
    ::fchmod(fd, 0600);
    size_t written = 0;
    bool ok = true;
    while (written < payload.size()) {
        const ssize_t n = ::write(fd, payload.data() + written, payload.size() - written);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { ok = false; break; }
        written += static_cast<size_t>(n);
    }
    if (ok && ::fsync(fd) != 0 && errno != EINVAL && errno != EROFS && errno != ENOTSUP) ok = false;
    if (::close(fd) != 0) ok = false;
    if (ok) {
        if (replace) {
            ok = ::rename(tmp.data(), path.c_str()) == 0;
        } else {
            // Use exclusive create semantics; do not overwrite another profile.
            struct stat existing{};
            if (::lstat(path.c_str(), &existing) == 0) ok = false;
            else {
                const int target = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
                if (target < 0) ok = false;
                else {
                    size_t cursor = 0;
                    while (cursor < payload.size()) {
                        const ssize_t n = ::write(target, payload.data() + cursor, payload.size() - cursor);
                        if (n < 0 && errno == EINTR) continue;
                        if (n <= 0) { ok = false; break; }
                        cursor += static_cast<size_t>(n);
                    }
                    if (::close(target) != 0) ok = false;
                    if (!ok) ::unlink(path.c_str());
                }
            }
        }
    }
    ::unlink(tmp.data());
    return ok;
}

struct Value {
    enum Kind { String, Number, Boolean } kind = String;
    std::string text;
    double number = 0.0;
    bool boolean = false;
    static Value str(std::string s) { Value v; v.text = std::move(s); return v; }
    static Value num(double x) { Value v; v.kind = Number; v.number = x; return v; }
    static Value flag(bool x) { Value v; v.kind = Boolean; v.boolean = x; return v; }
};
using Document = std::map<std::string, Value>;

inline void json_string(std::string& out, const std::string& str) {
    out += '"';
    static const char* hex = "0123456789abcdef";
    for (unsigned char c : str) {
        if (c == '"' || c == '\\') { out += '\\'; out += static_cast<char>(c); }
        else if (c < 32) {
            out += "\\u00"; out += hex[c >> 4]; out += hex[c & 15];
        } else out += static_cast<char>(c);
    }
    out += '"';
}

inline std::string json_encode(const Document& doc) {
    std::string out = "{\n";
    bool first = true;
    char buf[64];
    for (const auto& kv : doc) {
        if (!first) out += ",\n";
        first = false;
        out += "  "; json_string(out, kv.first); out += ": ";
        const Value& v = kv.second;
        if (v.kind == Value::String) json_string(out, v.text);
        else if (v.kind == Value::Boolean) out += v.boolean ? "true" : "false";
        else {
            std::snprintf(buf, sizeof(buf), "%.8g", v.number);
            out += buf;
        }
    }
    out += "\n}\n";
    return out;
}

class Reader {
    const std::string& s_;
    size_t p_ = 0;
    void space() { while (p_ < s_.size() && (s_[p_]==' ' || s_[p_]=='\t' || s_[p_]=='\r' || s_[p_]=='\n')) ++p_; }
    bool accept(char ch) { space(); if (p_ < s_.size() && s_[p_] == ch) { ++p_; return true; } return false; }
    static int digit(char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    }
    bool string(std::string& out) {
        if (!accept('"')) return false;
        out.clear();
        while (p_ < s_.size()) {
            unsigned char c = static_cast<unsigned char>(s_[p_++]);
            if (c == '"') return true;
            if (c < 32) return false;
            if (c == '\\') {
                if (p_ >= s_.size()) return false;
                c = static_cast<unsigned char>(s_[p_++]);
                if (c == '"' || c == '\\' || c == '/') {}
                else if (c == 'n') c = '\n';
                else if (c == 't') c = '\t';
                else if (c == 'r') c = '\r';
                else if (c == 'u') {
                    if (p_ + 4 > s_.size() || s_[p_] != '0' || s_[p_+1] != '0') return false;
                    const int hi = digit(s_[p_+2]), lo = digit(s_[p_+3]);
                    if (hi < 0 || lo < 0) return false;
                    c = static_cast<unsigned char>((hi << 4) | lo);
                    p_ += 4;
                } else return false;
            }
            out += static_cast<char>(c);
            if (out.size() > kMaxFile) return false;
        }
        return false;
    }
    bool value(Value& v) {
        space();
        if (p_ >= s_.size()) return false;
        if (s_[p_] == '"') { v.kind=Value::String; return string(v.text); }
        if (s_.compare(p_, 4, "true") == 0) { p_+=4; v=Value::flag(true); return true; }
        if (s_.compare(p_, 5, "false") == 0) { p_+=5; v=Value::flag(false); return true; }
        const size_t start=p_;
        if (s_[p_] == '-') ++p_;
        if (p_ >= s_.size()) return false;
        if (s_[p_] == '0') ++p_;
        else {
            if (s_[p_] < '1' || s_[p_] > '9') return false;
            while (p_ < s_.size() && s_[p_] >= '0' && s_[p_] <= '9') ++p_;
        }
        if (p_ < s_.size() && s_[p_] == '.') {
            ++p_; const size_t decimal=p_;
            while (p_ < s_.size() && s_[p_] >= '0' && s_[p_] <= '9') ++p_;
            if (decimal == p_) return false;
        }
        if (p_ < s_.size() && (s_[p_] == 'e' || s_[p_] == 'E')) {
            ++p_; if (p_ < s_.size() && (s_[p_] == '-' || s_[p_] == '+')) ++p_;
            const size_t exponent=p_;
            while (p_ < s_.size() && s_[p_] >= '0' && s_[p_] <= '9') ++p_;
            if (p_ == exponent) return false;
        }
        const std::string n = s_.substr(start,p_-start);
        char* end=nullptr; const double number=std::strtod(n.c_str(),&end);
        if (!end || *end || !std::isfinite(number)) return false;
        v=Value::num(number);
        return true;
    }
public:
    explicit Reader(const std::string& str):s_(str) {}
    bool parse(Document& doc) {
        doc.clear();
        if (!accept('{')) return false;
        if (accept('}')) { space(); return p_==s_.size(); }
        while (doc.size() < 192) {
            std::string key; Value value_item;
            if (!string(key) || !accept(':') || !value(value_item) || key.empty()) return false;
            if (!doc.emplace(std::move(key),std::move(value_item)).second) return false;
            if (accept('}')) { space(); return p_==s_.size(); }
            if (!accept(',')) return false;
        }
        return false;
    }
};

struct Field {
    enum Kind { Float, Integer, Boolean, Color } kind;
    std::string name;
    void* address;
    double minimum=0., maximum=0.;
};
inline std::vector<Field> fields() {
    std::vector<Field> entries;
    const auto add_float=[&](std::string n,float* p,double lo,double hi) {
        entries.push_back({Field::Float,std::move(n),p,lo,hi});
    };
    const auto add_int=[&](std::string n,int* p,int lo,int hi) {
        entries.push_back({Field::Integer,std::move(n),p,double(lo),double(hi)});
    };
    const auto add_bool=[&](std::string n,bool* p) {
        entries.push_back({Field::Boolean,std::move(n),p,0,1});
    };
    const auto add_color=[&](std::string n,ImVec4* p) {
        entries.push_back({Field::Color,std::move(n),p,0,1});
    };
    add_bool("chams.enabled",&cfg::chams::enabled);
    add_int("chams.style",&cfg::chams::style,0,3);
    add_float("chams.opacity",&cfg::chams::opacity,5.f,100.f);
    add_float("chams.range",&cfg::chams::range,5.f,600.f);
    add_color("chams.color",&cfg::chams::color);
    add_bool("chams.visible_color_enabled",&cfg::chams::visible_color_enabled);
    add_color("chams.visible_color",&cfg::chams::visible_color);
    add_float("chams.render_scale",&cfg::chams::render_scale,40.f,75.f);
    add_bool("recoil.no_recoil",&cfg::recoil::no_recoil);
    add_bool("aim.enabled",&cfg::aim::enabled);
    add_bool("aim.fire_check",&cfg::aim::fire_check);
    add_bool("aim.visible_check",&cfg::aim::visible_check);
    add_bool("aim.draw_fov",&cfg::aim::draw_fov);
    add_int("aim.target_priority",&cfg::aim::target_mode,0,2);
    add_int("aim.target_bone",&cfg::aim::bone,0,3);
    add_int("aim.target_bone_mask",&cfg::aim::bone_mask,1,aim_multi_bone::kAll);
    add_bool("aim.require_bone",&cfg::aim::require_bone);
    for (const auto& e : aim_prefs::floats()) add_float(std::string("aim.")+e.name,e.value,e.lo,e.hi);
    add_color("aim.fov_color",&cfg::aim::fov_col);
    add_bool("world.bomb_timer", &cfg::world::bomb_timer);
    add_bool("exploits.third_person",&cfg::exploits::third_person);
    add_float("exploits.third_person_distance",&cfg::exploits::third_person_distance,1.f,5.f);
    add_float("exploits.third_person_height",&cfg::exploits::third_person_height,-.2f,1.5f);
    add_float("exploits.third_person_shoulder",&cfg::exploits::third_person_shoulder,-1.f,1.f);
#define AL_PROFILE_FLAG(name) add_bool("esp." #name,&cfg::esp::name)
    AL_PROFILE_FLAG(box); AL_PROFILE_FLAG(health);
    AL_PROFILE_FLAG(distance); AL_PROFILE_FLAG(weapon); AL_PROFILE_FLAG(bomber);
    AL_PROFILE_FLAG(target_line); AL_PROFILE_FLAG(snapline); AL_PROFILE_FLAG(headdot);
    AL_PROFILE_FLAG(box_3d); AL_PROFILE_FLAG(offscreen); AL_PROFILE_FLAG(skeleton_joints);
    AL_PROFILE_FLAG(china_hat); AL_PROFILE_FLAG(target_highlight);
#undef AL_PROFILE_FLAG
    for (const auto& e:esp_style_prefs::floats()) add_float(std::string("esp.")+e.key,e.value,e.low,e.high);
    for (const auto& e:esp_style_prefs::ints()) add_int(std::string("esp.")+e.key,e.value,e.low,e.high);
    for (const auto& e:esp_style_prefs::flags()) add_bool(std::string("esp.")+e.key,e.value);
    for (const auto& e:esp_style_prefs::colors()) add_color(std::string("esp.")+e.key,e.value);
    return entries;
}

inline std::string color_string(const ImVec4& c) {
    char b[128];
    std::snprintf(b,sizeof(b),"%.6f %.6f %.6f %.6f",c.x,c.y,c.z,c.w);
    return b;
}
inline bool parse_color(const std::string& text,ImVec4& out) {
    float r,g,b,a; char extra;
    if (std::sscanf(text.c_str(),"%f %f %f %f %c",&r,&g,&b,&a,&extra) != 4 ||
        !std::isfinite(r) || !std::isfinite(g) || !std::isfinite(b) || !std::isfinite(a) ||
        r < 0 || r > 1 || g < 0 || g > 1 || b < 0 || b > 1 || a < 0 || a > 1) return false;
    out=ImVec4(r,g,b,a);
    return true;
}
inline Document snapshot(const std::string& name) {
    Document doc;
    doc["format"]=Value::str(kFormat);
    doc["name"]=Value::str(name);
    for (const auto& e: fields()) {
        switch(e.kind) {
        case Field::Float: doc[e.name]=Value::num(*static_cast<float*>(e.address));break;
        case Field::Integer: doc[e.name]=Value::num(*static_cast<int*>(e.address));break;
        case Field::Boolean: doc[e.name]=Value::flag(*static_cast<bool*>(e.address));break;
        case Field::Color: doc[e.name]=Value::str(color_string(*static_cast<ImVec4*>(e.address)));break;
        }
    }
    return doc;
}
inline bool metadata(const Document& doc, const std::string& expected_name) {
    const auto f=doc.find("format"), n=doc.find("name");
    return f!=doc.end() && n!=doc.end() && f->second.kind==Value::String &&
           n->second.kind==Value::String && f->second.text==kFormat &&
           n->second.text==expected_name && valid_name(n->second.text);
}
inline bool validate(const Document& doc,const std::string& name) {
    if (!metadata(doc,name)) return false;
    for (const auto& e:fields()) {
        const auto it=doc.find(e.name);
        // Historical profiles predate the optional third-person sliders.
        // Preserve access to these profiles while rejecting any unrelated
        // missing field (which remains an invalid/truncated profile).
        if (it==doc.end()) {
            if(e.name.rfind("chams.",0)==0)continue;
            if (e.name.rfind("world.",0)==0 ||
                e.name.rfind("anti_aim.",0)==0 ||
                e.name.rfind("movement.",0)==0 ||
                e.name.rfind("peeker.",0)==0 ||
                e.name.rfind("exploits.third_person", 0) == 0 ||
                e.name.rfind("aim.recoil.", 0) == 0 ||
                e.name=="recoil.no_recoil" ||
                e.name=="esp.name" ||
                e.name=="aim.selected_joint" ||
                e.name=="aim.target_bone" ||
                e.name=="aim.target_bone_mask" ||
                e.name=="aim.require_bone" ||
                e.name=="aim.visible_check" ||
                e.name=="aim.smooth_ms" ||
                e.name=="esp.china_hat" || e.name=="esp.target_highlight" ||
                e.name=="esp.hat_color" || e.name=="esp.hat_radius" ||
                e.name=="esp.crosshair_outline" ||
                e.name=="esp.damage_color" ||
                e.name=="esp.name_bg_alpha" || e.name=="esp.name_bg_rounding" ||
                e.name=="esp.name_background" ||
                e.name.find("_pos_x")!=std::string::npos ||
                e.name.find("_pos_y")!=std::string::npos) continue;
            return false;
        }
        const Value& v=it->second;
        if (e.kind==Field::Float || e.kind==Field::Integer) {
            if (v.kind!=Value::Number || !std::isfinite(v.number) ||
                v.number<e.minimum || v.number>e.maximum) return false;
            if (e.kind==Field::Integer && std::floor(v.number)!=v.number) return false;
        } else if (e.kind==Field::Boolean) {
            if (v.kind!=Value::Boolean) return false;
        } else {
            ImVec4 color;
            if (v.kind!=Value::String || !parse_color(v.text,color)) return false;
        }
    }
    return true;
}
inline void apply_document(const Document& doc) {
    // Caller has already validated the entire snapshot: no partial updates.
    // Old profiles have no recoil keys: never inherit ON from the active session.
    cfg::recoil::no_recoil = false;
    cfg::movement::bunny_hop = false;
    cfg::movement::auto_strafe = false;
    cfg::peeker::enabled = false;
    cfg::exploits::anti_aim = false;
    cfg::trigger::reset();
    cfg::skins::enabled = false; // Legacy sessions never enable hidden skins.
    cfg::aim::bone = 0; // legacy selector
    cfg::aim::bone_mask = 1; // missing in older profiles: default to head
    cfg::aim::require_bone = false;
    cfg::esp::china_hat = false;
    cfg::esp::target_highlight = false;
    cfg::world::bomb_timer = false;
    cfg::aim::visible_check = false; // missing toggle in older profiles must never inherit ON
    // Older Vision profiles stored a smoothing divisor, not milliseconds.
    if (doc.find("aim.smooth_ms") == doc.end()) {
        auto legacy = doc.find("aim.smooth");
        if (legacy == doc.end()) legacy = doc.find("aim.smooth_yaw");
        if (legacy != doc.end() && legacy->second.kind == Value::Number &&
            std::isfinite(legacy->second.number)) {
            cfg::aim::smooth_ms = std::clamp(
                static_cast<float>(legacy->second.number) * 18.f, 0.f, 500.f);
        }
    }
    for (const auto& e: fields()) {
        const auto it=doc.find(e.name);
        if (it==doc.end()) continue; // Optional values keep the live defaults.
        const Value& v=it->second;
        switch(e.kind) {
        case Field::Float: *static_cast<float*>(e.address)=static_cast<float>(v.number);break;
        case Field::Integer: *static_cast<int*>(e.address)=static_cast<int>(v.number);break;
        case Field::Boolean: *static_cast<bool*>(e.address)=v.boolean;break;
        case Field::Color: {
            ImVec4 color; if (parse_color(v.text,color)) *static_cast<ImVec4*>(e.address)=color;
            break;
        }
        }
    }
    if (doc.find("aim.target_bone_mask") == doc.end())
        cfg::aim::bone_mask = 1 << std::clamp(cfg::aim::bone,0,3);
    cfg::aim::bone = aim_multi_bone::first(cfg::aim::bone_mask);
    // The simplified Aim page does not expose legacy fire/strict/priority
    // settings, so older profiles cannot keep them active invisibly.
    aim_simple_controls::normalize();
}
inline bool save_encrypted(const std::string& name,const Document& doc,bool replace) {
    if (!valid_name(name) || !validate(doc,name)) return false;
    if (!replace && name_taken(name)) return false;
    std::string password;
    if(!device_password(password)) return false;
    std::string salt,nonce,cipher,tag;
    std::string plaintext=json_encode(doc);
    const bool sealed=profile_crypto::seal(plaintext,name,password,salt,nonce,cipher,tag);
    if (!plaintext.empty()) profile_crypto::wipe(&plaintext[0],plaintext.size());
    if (!password.empty()) profile_crypto::wipe(&password[0],password.size());
    if (!sealed) return false;
    Document envelope;
    envelope["format"]=Value::str(kEnvelopeFormat);
    envelope["cipher"]=Value::str("chacha20-hmac-sha256");
    envelope["kdf"]=Value::str("pbkdf2-hmac-sha256-200000");
    envelope["salt"]=Value::str(salt);
    envelope["nonce"]=Value::str(nonce);
    envelope["payload"]=Value::str(cipher);
    envelope["tag"]=Value::str(tag);
    return write_file(file_path(name),json_encode(envelope),replace);
}
inline bool load_document(const std::string& name,Document& doc) {
    const std::string path=file_path(name);
    std::string text;
    Document envelope;
    if (path.empty() || !read_file(path,text) || !Reader(text).parse(envelope)) return false;
    auto str=[&](const char* key)->std::string {
        auto it=envelope.find(key);
        return it!=envelope.end() && it->second.kind==Value::String ? it->second.text : std::string();
    };
    if(envelope.size()!=7 || str("format")!=kEnvelopeFormat ||
       str("cipher")!="chacha20-hmac-sha256" || str("kdf")!="pbkdf2-hmac-sha256-200000") return false;
    std::string password;
    if(!device_password(password)) return false;
    std::string plain;
    const bool decrypted=profile_crypto::open(name,password,str("salt"),str("nonce"),str("payload"),str("tag"),plain);
    if (!password.empty()) profile_crypto::wipe(&password[0],password.size());
    if(!decrypted) return false;
    bool ok=Reader(plain).parse(doc) && validate(doc,name);
    if(!plain.empty()) profile_crypto::wipe(&plain[0],plain.size());
    return ok;
}
inline bool legacy_profile(const std::string& name) {
    std::string text;
    Document obj;
    if(!read_file(file_path(name),text) || !Reader(text).parse(obj)) return false;
    auto it=obj.find("format");
    return it!=obj.end() && it->second.kind==Value::String &&
           it->second.text==kLegacyEnvelopeFormat;
}
inline bool create(const std::string& name) {
    return valid_name(name) && save_encrypted(name,snapshot(name),false);
}
inline bool update(const std::string& name) {
    Document previous;
    return load_document(name,previous) && save_encrypted(name,snapshot(name),true);
}
inline bool apply(const std::string& name) {
    Document doc;
    if (!load_document(name,doc)) return false;
    apply_document(doc);
    return true;
}
inline bool remove(const std::string& name) {
    const std::string path=file_path(name);
    if (path.empty()) return false;
    struct stat st{};
    if (::lstat(path.c_str(),&st)!=0 || !S_ISREG(st.st_mode)) return false;
    if (::unlink(path.c_str())!=0) return false;
    if (active_profile()==name) active_profile().clear();
    return true;
}
inline bool rename_profile(const std::string& source,const std::string& dest) {
    if (!valid_name(source) || !valid_name(dest) || source==dest) return false;
    Document doc;
    if (!load_document(source,doc)) return false;
    doc["name"]=Value::str(dest);
    if (!save_encrypted(dest,doc,false)) return false;
    if (remove(source)) return true;
    remove(dest);
    return false;
}
inline std::vector<std::string> list() {
    std::vector<std::string> names;
    DIR* d=::opendir(directory().c_str());
    if (!d) return names;
    while (const dirent* e=::readdir(d)) {
        const std::string file=e->d_name;
        if (file.size() <= 5 || file.compare(file.size()-5,5,".json") != 0) continue;
        const std::string name=file.substr(0,file.size()-5);
        if (!valid_name(name)) continue;
        struct stat st{};
        const std::string path=file_path(name);
        if (::lstat(path.c_str(),&st)==0 && S_ISREG(st.st_mode)) names.push_back(name);
        if (names.size()>=100) break;
    }
    ::closedir(d);
    std::sort(names.begin(),names.end());
    return names;
}
inline bool select(const std::string& name) {
    Document doc;
    if (!load_document(name,doc)) return false;
    apply_document(doc);
    active_profile()=name;
    return true;
}
inline std::string selected() { return active_profile(); }
inline bool remember(const std::string& name) {
    const std::string path=file_path(name);
    struct stat st{};
    if (path.empty() || ::lstat(path.c_str(),&st)!=0 || !S_ISREG(st.st_mode)) return false;
    active_profile()=name;
    return true;
}
} // namespace ui::profile_store
