#pragma once
// Profile filenames use a small, bounded ASCII character set.
#include <cstddef>
#include <cstring>

namespace ui::virtual_name_keyboard {
inline bool permitted(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '_';
}
inline bool append(char* out, std::size_t capacity, char c) {
    if (!out || !capacity || !permitted(c)) return false;
    const std::size_t n = std::strlen(out);
    if (n >= capacity - 1) return false;
    out[n] = c;
    out[n + 1] = '\0';
    return true;
}
inline bool backspace(char* out) {
    if (!out || !*out) return false;
    out[std::strlen(out) - 1] = '\0';
    return true;
}
}
