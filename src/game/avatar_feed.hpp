#pragma once
// A validated handoff between a cooperating, authorized player-profile source
// and the ESP Name renderer. No guessing by nickname or network object ID.
// File format (UTF-8, tab separated):
//   AL_AVATAR_V1<TAB>pid<TAB>world-address-in-hex
//   actor<TAB>account-uid<TAB>avatar-id<TAB>pf_unique.png
// The provider must independently verify the actor -> account relation.
#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>
#include <utility>

namespace avatar_feed {
constexpr unsigned kMaxActor = 64;
struct Entry {
    std::string account_uid;
    std::string avatar_id;
    std::string filename;
    explicit operator bool() const {
        return !account_uid.empty() && !avatar_id.empty() && !filename.empty();
    }
};
struct Snapshot {
    int pid = -1;
    uint64_t world = 0;
    std::array<Entry, kMaxActor + 1> actors{};
    unsigned count = 0;
    bool valid = false;
    const Entry* for_net_id(uint32_t net_id) const {
        const unsigned actor = net_id >> 24;
        if (!valid || actor < 1 || actor > kMaxActor || !actors[actor]) return nullptr;
        return &actors[actor];
    }
};
enum class Status { Accepted, MissingHeader, WrongSession, InvalidRow, DuplicateActor, TooLarge };

inline bool safe_key(const std::string& s) {
    if (s.empty() || s.size() > 128) return false;
    for (unsigned char c : s) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return false;
    }
    return true;
}
inline bool safe_filename(const std::string& s) {
    if (s.size() < 8 || s.size() > 90 || s.compare(0, 3, "pf_") != 0) return false;
    if (!safe_key(s)) return false; // in particular, no path separators or '..' traversal
    if (s.find("..") != std::string::npos) return false;
    const auto dot = s.rfind('.');
    if (dot == std::string::npos) return false;
    const std::string ext = s.substr(dot);
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg";
}
inline std::vector<std::string> columns(const std::string& line) {
    std::vector<std::string> out;
    size_t start = 0;
    for (;;) {
        const size_t next = line.find('\t', start);
        out.push_back(line.substr(start, next == std::string::npos ? next : next - start));
        if (next == std::string::npos) break;
        start = next + 1;
    }
    return out;
}
inline bool parse_number(const std::string& s, unsigned long long& result, int base = 10) {
    if (s.empty() || s[0] == '-' || s[0] == '+' || s[0] == ' ') return false;
    char* end = nullptr;
    errno = 0;
    const auto val = std::strtoull(s.c_str(), &end, base);
    if (errno || !end || *end) return false;
    result = val;
    return true;
}
inline Status parse(const std::string& data, int expected_pid, uint64_t expected_world, Snapshot& out) {
    out = {};
    if (data.size() > 32768) return Status::TooLarge;
    if (expected_pid <= 0 || expected_world == 0) return Status::WrongSession;
    const size_t header_end = data.find('\n');
    if (header_end == std::string::npos) return Status::MissingHeader;
    const auto header = columns(data.substr(0, header_end));
    if (header.size() != 3 || header[0] != "AL_AVATAR_V1") return Status::MissingHeader;
    unsigned long long pid = 0, world = 0;
    if (!parse_number(header[1], pid) || !parse_number(header[2], world, 16) ||
        pid != static_cast<unsigned long long>(expected_pid) || world != expected_world)
        return Status::WrongSession;
    Snapshot candidate{};
    candidate.pid = expected_pid;
    candidate.world = expected_world;
    size_t start = header_end + 1;
    while (start < data.size()) {
        size_t end = data.find('\n', start);
        if (end == std::string::npos) end = data.size();
        const std::string line = data.substr(start, end - start);
        start = end + 1;
        if (line.empty()) continue;
        const auto col = columns(line);
        if (col.size() != 4) return Status::InvalidRow;
        unsigned long long actor = 0;
        if (!parse_number(col[0], actor) || actor < 1 || actor > kMaxActor ||
            !safe_key(col[1]) || !safe_key(col[2]) || !safe_filename(col[3]))
            return Status::InvalidRow;
        if (candidate.actors[actor]) return Status::DuplicateActor;
        for (const auto& item : candidate.actors)
            if (item && item.account_uid == col[1]) return Status::InvalidRow;
        candidate.actors[actor] = {col[1], col[2], col[3]};
        ++candidate.count;
    }
    candidate.valid = true;
    out = std::move(candidate);
    return Status::Accepted;
}
} // namespace avatar_feed
