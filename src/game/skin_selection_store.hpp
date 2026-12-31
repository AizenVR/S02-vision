#pragma once
// Adapted from the reference selection store. This persists catalogue choices;
// it does not mutate game inventory, materials, or network state.
#include "agent_catalog.hpp"
#include "glove_catalog.hpp"
#include "skin_catalog.hpp"
#include "curtis_skin_ids.hpp"
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace skin_selection_store {
struct Selection {
    std::map<int, int> weapons;
    int gloves = 0;
    int agent = 0;
};

inline bool valid_weapon_skin(int weapon, int skin) {
    if (weapon < 1 || weapon > 127) return false;
    if (skin == 0) return true;
    return curtis_skin_ids::compatible(weapon, skin);
}
inline bool valid_glove(int id) {
    if (id == 0) return true;
    for (const auto& item : glove_catalog::entries)
        if (item.id == id) return true;
    return false;
}
inline bool valid_agent(int id) { return agent_catalog::valid(id); }
inline bool valid(const Selection& item) {
    if (!valid_glove(item.gloves) || !valid_agent(item.agent) || item.weapons.size() > 127) return false;
    for (const auto& row : item.weapons)
        if (!valid_weapon_skin(row.first, row.second)) return false;
    return true;
}

inline std::string directory() {
    const char* override_path = std::getenv("VISION_SKIN_DIR");
    return override_path && *override_path ? override_path : "/sdcard/VISION-Configs";
}
inline bool ensure_directory() {
    const auto path = directory();
    if (::mkdir(path.c_str(), 0700) != 0 && errno != EEXIST) return false;
    struct stat st{};
    return ::lstat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
inline std::string path() { return directory() + "/skin-selection.cfg"; }
inline bool parse_int(const std::string& text, int& value) {
    if (text.empty() || text.size() > 11) return false;
    char* end = nullptr;
    errno = 0;
    const long parsed = std::strtol(text.c_str(), &end, 10);
    if (errno || end != text.data() + text.size() || parsed < 0 || parsed > 2147483647L) return false;
    value = static_cast<int>(parsed);
    return true;
}
inline bool decode(const std::string& bytes, Selection& result) {
    if (bytes.size() > 8192 || bytes.find('\0') != std::string::npos) return false;
    const std::string header = "VISION_SKINS 1\n";
    if (bytes.compare(0, header.size(), header) != 0 || bytes.empty() || bytes.back() != '\n') return false;
    Selection candidate{};
    bool seen_gloves = false, seen_agent = false;
    size_t pos = header.size(), lines = 0;
    while (pos < bytes.size()) {
        const size_t end = bytes.find('\n', pos);
        if (end == std::string::npos || ++lines > 129) return false;
        const auto line = bytes.substr(pos, end - pos);
        pos = end + 1;
        const size_t equal = line.find('=');
        if (equal == std::string::npos || line.find('=', equal + 1) != std::string::npos) return false;
        const auto key = line.substr(0, equal);
        int id = 0;
        if (!parse_int(line.substr(equal + 1), id)) return false;
        if (key == "gloves") {
            if (seen_gloves) return false;
            seen_gloves = true;
            candidate.gloves = id;
        } else if (key == "agent") {
            if (seen_agent) return false;
            seen_agent = true;
            candidate.agent = id;
        } else {
            int weapon = 0;
            if (!parse_int(key, weapon) || !valid_weapon_skin(weapon, id) ||
                !candidate.weapons.emplace(weapon, id).second) return false;
        }
    }
    if (!seen_gloves || !seen_agent || !valid(candidate)) return false;
    result = std::move(candidate);
    return true;
}
inline std::string encode(const Selection& state) {
    if (!valid(state)) return {};
    std::string bytes = "VISION_SKINS 1\ngloves=" + std::to_string(state.gloves) +
                        "\nagent=" + std::to_string(state.agent) + "\n";
    for (const auto& row : state.weapons)
        bytes += std::to_string(row.first) + "=" + std::to_string(row.second) + "\n";
    return bytes.size() <= 8192 ? bytes : std::string{};
}
inline bool read(Selection& result) {
    const int fd = ::open(path().c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return false;
    struct stat st{};
    bool ok = ::fstat(fd, &st) == 0 && S_ISREG(st.st_mode) &&
              st.st_size > 0 && st.st_size <= 8192;
    std::string bytes;
    char block[512];
    while (ok) {
        const ssize_t n = ::read(fd, block, sizeof(block));
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 || bytes.size() + static_cast<size_t>(n) > 8192) { ok = false; break; }
        if (!n) break;
        bytes.append(block, static_cast<size_t>(n));
    }
    if (::close(fd) != 0) ok = false;
    return ok && decode(bytes, result);
}
inline bool write(const Selection& state) {
    const auto contents = encode(state);
    if (contents.empty() || !ensure_directory()) return false;
    auto pattern = directory() + "/.vision_skin_tmp_XXXXXX";
    std::vector<char> tmp(pattern.begin(), pattern.end());
    tmp.push_back('\0');
    const int fd = ::mkstemp(tmp.data());
    if (fd < 0) return false;
    bool ok = ::fchmod(fd, 0600) == 0;
    size_t offset = 0;
    while (ok && offset < contents.size()) {
        const ssize_t n = ::write(fd, contents.data() + offset, contents.size() - offset);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { ok = false; break; }
        offset += static_cast<size_t>(n);
    }
    if (ok && ::fsync(fd) != 0) ok = false;
    if (::close(fd) != 0) ok = false;
    if (ok) ok = (::rename(tmp.data(), path().c_str()) == 0);
    if (!ok) ::unlink(tmp.data());
    return ok;
}
}  // namespace skin_selection_store
