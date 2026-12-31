// Native asset loader for the self-contained Android release.
// No networking, device identification, or telemetry is implemented here.
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

namespace {
struct Asset { std::string name; std::uint64_t length; };

bool valid_name(const std::string& name) {
    if (name.empty() || name.size() > 128 || name == "." || name == "..") return false;
    if (name.find("..") != std::string::npos) return false;
    return std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '_' || c == '-' || c == '.';
    });
}

bool read_manifest(const char* script, std::vector<Asset>& items) {
    std::ifstream f(script);
    if (!f) return false;
    std::string line;
    bool inside = false;
    while (std::getline(f, line)) {
        if (!inside) { if (line == "#__MANIFEST__") inside = true; continue; }
        if (line == "#__END__") return true;
        if (line.size() < 2 || line[0] != '#') return false;
        std::istringstream record(line.substr(1));
        Asset a{};
        std::string trailing;
        if (!(record >> a.name >> a.length) || (record >> trailing) || !valid_name(a.name)) return false;
        if (a.length > 128ULL * 1024 * 1024 || items.size() >= 64) return false;
        for (const auto& existing : items) if (existing.name == a.name) return false;
        items.push_back(a);
    }
    // Some historical releases have no assets/ directory or manifest.
    return !inside;
}

int digit(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

bool read_compressed(const char* script, const std::string& name, std::vector<unsigned char>& bytes) {
    std::ifstream f(script);
    if (!f) return false;
    const std::string begin = "#__ASSET_" + name + "__";
    std::string line;
    bool inside = false, ended = false, padding = false;
    unsigned int acc = 0;
    int bits = -8;
    while (std::getline(f, line)) {
        if (!inside) { if (line == begin) inside = true; continue; }
        if (line == "#__END__") { ended = true; break; }
        if (line.empty() || line[0] != '#') return false;
        for (std::size_t i = 1; i < line.size(); ++i) {
            unsigned char c = static_cast<unsigned char>(line[i]);
            if (c == '=') { padding = true; continue; }
            if (padding || digit(c) < 0) return false;
            acc = (acc << 6) | static_cast<unsigned int>(digit(c));
            bits += 6;
            if (bits >= 0) {
                bytes.push_back(static_cast<unsigned char>((acc >> bits) & 255U));
                bits -= 8;
            }
            if (bytes.size() > 128ULL * 1024 * 1024) return false;
        }
    }
    return inside && ended && !bytes.empty();
}

bool same_size(const std::string& path, std::uint64_t length) {
    struct stat st{};
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode) &&
           static_cast<std::uint64_t>(st.st_size) == length;
}

bool inflate_to_file(const std::vector<unsigned char>& source, const std::string& target, std::uint64_t expected) {
    const std::string tmp = target + ".new";
    FILE* out = std::fopen(tmp.c_str(), "wb");
    if (!out) return false;
    z_stream z{};
    bool okay = false;
    if (inflateInit2(&z, MAX_WBITS + 16) == Z_OK) {
        z.next_in = const_cast<Bytef*>(source.data());
        z.avail_in = static_cast<uInt>(source.size());
        std::uint64_t count = 0;
        int status = Z_OK;
        unsigned char buffer[16384];
        while (status == Z_OK) {
            z.next_out = buffer;
            z.avail_out = sizeof(buffer);
            status = inflate(&z, Z_NO_FLUSH);
            if (status != Z_OK && status != Z_STREAM_END) break;
            const std::size_t n = sizeof(buffer) - z.avail_out;
            count += n;
            if (count > expected || (n && std::fwrite(buffer, 1, n, out) != n)) break;
        }
        okay = status == Z_STREAM_END && count == expected && z.avail_in == 0;
        inflateEnd(&z);
    }
    if (std::fclose(out) != 0) okay = false;
    if (okay) okay = std::rename(tmp.c_str(), target.c_str()) == 0;
    if (!okay) std::remove(tmp.c_str());
    return okay;
}
} // namespace

int al_native_sync_assets(const char* launcher, const char* directory, bool force) {
    if (!launcher || !directory || !*launcher || !*directory) return 2;
    std::vector<Asset> items;
    if (!read_manifest(launcher, items)) {
        std::fprintf(stderr, "[AL] Invalid asset manifest\n");
        return 2;
    }
    for (const auto& a : items) {
        const std::string target = std::string(directory) + "/" + a.name;
        if (!force && same_size(target, a.length)) continue;
        std::vector<unsigned char> compressed;
        if (!read_compressed(launcher, a.name, compressed) ||
            !inflate_to_file(compressed, target, a.length)) {
            std::fprintf(stderr, "[AL] Asset verification failed: %s\n", a.name.c_str());
            return 3;
        }
    }
    return 0;
}
