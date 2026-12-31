#pragma once
// Validation for the optional in-memory avatar cache; no made-up portraits.
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace avatar_live_probe {
inline bool safe_id(const std::string& id) {
    if (id.empty() || id.size() > 128) return false;
    // An identifier may contain '-' and '_' but is never treated as a path.
    for (unsigned char c : id) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
              (c >= 'A' && c <= 'Z') || c == '_' || c == '-' || c == '.')) return false;
    }
    return id.find("..") == std::string::npos;
}
enum class Format { None, Png, Jpeg };
inline Format inspect(const std::vector<unsigned char>& raw) {
    if (raw.size() < 16 || raw.size() > 1024 * 1024) return Format::None;
    static constexpr unsigned char png[] = {137,80,78,71,13,10,26,10};
    bool is_png = true;
    for (unsigned i = 0; i < 8; ++i) if (raw[i] != png[i]) is_png = false;
    if (is_png) return Format::Png;
    if (raw[0] == 0xff && raw[1] == 0xd8 && raw[2] == 0xff) return Format::Jpeg;
    return Format::None;
}
inline std::string filename(const std::string& avatar_id, Format fmt) {
    if (!safe_id(avatar_id) || fmt == Format::None) return {};
    // Only a one-way identifier digest is persisted in the temporary filename.
    uint64_t h = 14695981039346656037ull;
    for (unsigned char c : avatar_id) { h ^= c; h *= 1099511628211ull; }
    char buf[48];
    std::snprintf(buf, sizeof(buf), "pf_%016llx%s",
                  (unsigned long long)h, fmt == Format::Png ? ".png" : ".jpg");
    return buf;
}
} // namespace avatar_live_probe
