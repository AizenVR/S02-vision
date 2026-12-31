#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace nickname_quality {
// Input is a decoded managed UTF-16 string. Reject malformed UTF-8 and
// noncharacters rather than accidentally rendering arbitrary object memory.
inline bool valid_utf8(const std::string& value) {
    if (value.empty()) return false;
    size_t i = 0, points = 0;
    while (i < value.size()) {
        const unsigned char first = static_cast<unsigned char>(value[i]);
        uint32_t cp = 0;
        unsigned n = 0;
        if (first < 0x80) { cp = first; n = 1; }
        else if (first >= 0xC2 && first <= 0xDF) { cp = first & 0x1F; n = 2; }
        else if (first >= 0xE0 && first <= 0xEF) { cp = first & 0x0F; n = 3; }
        else if (first >= 0xF0 && first <= 0xF4) { cp = first & 0x07; n = 4; }
        else return false;
        if (i + n > value.size()) return false;
        for (unsigned k = 1; k < n; ++k) {
            const unsigned char c = static_cast<unsigned char>(value[i+k]);
            if ((c & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (c & 0x3F);
        }
        if ((n == 2 && cp < 0x80) || (n == 3 && cp < 0x800) ||
            (n == 4 && cp < 0x10000) || cp > 0x10FFFF ||
            (cp >= 0xD800 && cp <= 0xDFFF) ||
            (cp >= 0xFDD0 && cp <= 0xFDEF) ||
            (cp & 0xFFFE) == 0xFFFE) return false;
        if (cp < 0x20 || cp == 0x7F || (cp >= 0x80 && cp <= 0x9F) ||
            cp == 0x200B || cp == 0xFEFF) return false;
        ++points;
        if (points > 32) return false;
        i += n;
    }
    return points > 0;
}
inline bool looks_like_internal_token(const std::string& value) {
    if (!valid_utf8(value)) return true;
    size_t ascii_upper = 0, ascii_lower = 0, underscores = 0;
    for (unsigned char ch : value) {
        if (ch >= 'A' && ch <= 'Z') ++ascii_upper;
        else if (ch >= 'a' && ch <= 'z') ++ascii_lower;
        else if (ch == '_') ++underscores;
    }
    // Known engine/mesh aliases from the failing Android log.
    if (value.find("Behaviour.On") != std::string::npos ||
        value.find("Controller.On") != std::string::npos ||
        value.find(".OnCreate") != std::string::npos ||
        value.find(".OnDestroy") != std::string::npos) return true;
    if (value == "LOD" || value == "LOD_0" || value == "LOD_1" ||
        value == "LOD_2" || value == "LOD_3" ||
        value == "Default" || value == "Disabled" || value == "Enabled" ||
        value == "<name unavailable>") return true;
    if (value.rfind("LOD_", 0) == 0 && value.size() <= 7) return true;
    // The live 1.0.123 log incorrectly displayed _magazineCriticalColor as a
    // nickname.  Engine shader/resource fields commonly follow this pattern.
    if (value.size() >= 16 && value.front() == '_' &&
        ascii_upper >= 2 && ascii_lower >= 6) return true;
    // Frequent names for resources and enum members, not real user IDs.
    if (underscores >= 2 && ascii_upper >= 10 && ascii_lower == 0 &&
        value.size() >= 22) return true;
    return false;
}
} // namespace nickname_quality
