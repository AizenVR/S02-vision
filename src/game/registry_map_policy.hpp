#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace registry_map_policy {

enum class Tier : std::uint8_t { Excluded, Primary, Deferred };
inline constexpr std::uint64_t kMinBytes = 256ULL * 1024;
inline constexpr std::uint64_t kPrimaryMaxBytes = 128ULL * 1024 * 1024;
inline constexpr std::uint64_t kDeferredMaxBytes = 1024ULL * 1024 * 1024;

inline Tier classify(std::uint64_t begin, std::uint64_t end,
                     bool readable, bool writable, const std::string& name) {
    if (!readable || !writable || end <= begin ||
        name.find('/') != std::string::npos ||
        name.find("[stack") != std::string::npos) return Tier::Excluded;
    const auto bytes = end - begin;
    if (bytes < kMinBytes || bytes > kDeferredMaxBytes) return Tier::Excluded;
    return bytes <= kPrimaryMaxBytes ? Tier::Primary : Tier::Deferred;
}

template<class Map>
inline bool contains(const std::vector<Map>& maps, std::uint64_t address) {
    for (const auto& map : maps)
        if (map.begin <= address && address < map.end) return true;
    return false;
}

inline bool enable_deferred(unsigned completed_primary_cycles, bool hinted_deferred,
                            bool primary_empty = false) {
    return completed_primary_cycles > 0 || hinted_deferred || primary_empty;
}

} // namespace registry_map_policy
