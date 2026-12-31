
// ================================================================================
// ==================================================
//  Bot:     t.me/imguisource_bot
//  Channel: t.me/ImGui_Source_FIXNEY (ImGui Source)
//  Channel: t.me/il2cpp_src (shit src 🧨)
// ==================================================
// ================================================================================

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>

namespace chat_interval {
// chat.interval has always used seconds. Keep valid legacy choices, including
// the former 3-second minimum; only clamp values outside the supported range.
inline constexpr float minimum = 10.f, maximum = 120.f, fallback = 15.f;
inline constexpr long long minimum_ms = 10000;
inline float seconds(float value) {
    return std::isfinite(value) ? std::clamp(value, minimum, maximum) : fallback;
}
inline long long milliseconds(float value) {
    return std::max(minimum_ms, static_cast<long long>(seconds(value) * 1000.f));
}

// Presets retain full config text even before being applied. Normalize just
// this key on import/export too, without applying other preset settings.
inline std::string normalize_config(const std::string& text) {
    std::istringstream input(text);
    std::string result, line;
    while (std::getline(input, line)) {
        const auto eq = line.find('=');
        const auto first = line.find_first_not_of(" \t\r");
        const auto last = eq == std::string::npos ? std::string::npos : line.find_last_not_of(" \t\r", eq - 1);
        if (first != std::string::npos && last != std::string::npos &&
            line.substr(first, last - first + 1) == "chat.interval") {
            const char* start = line.c_str() + eq + 1;
            char* end = nullptr;
            const float value = std::strtof(start, &end);
            char number[48];
            std::snprintf(number, sizeof(number), "%.9g", double(seconds(end == start ? fallback : value)));
            line = "chat.interval=" + std::string(number);
        }
        result += line + '\n';
    }
    return result;
}
}
