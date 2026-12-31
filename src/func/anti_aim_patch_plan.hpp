#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace anti_aim_patch_plan {
struct Write { std::uint64_t aligned_address{}, word{}; };
struct Plan { std::array<Write, 3> writes{}; std::size_t size{}; };

template<class Read>
bool prepare(std::uint64_t address, const std::array<std::uint32_t, 4>& replacement,
             Read&& read, Plan& result) noexcept {
    result = {};
    if (!address || (address & 3) || address > UINT64_MAX - sizeof(replacement))
        return false;
    const std::uint64_t first = address & ~std::uint64_t(7);
    const std::uint64_t end = address + sizeof(replacement);
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(replacement.data());
    for (std::uint64_t aligned = first; aligned < end; aligned += 8) {
        if (result.size >= result.writes.size()) return false;
        std::uint8_t current[8]{};
        if (!read(aligned, current, sizeof(current))) return false;
        const std::uint64_t from = std::max(address, aligned);
        const std::uint64_t to = std::min(end, aligned + 8);
        std::memcpy(current + (from - aligned), bytes + (from - address),
                    static_cast<std::size_t>(to - from));
        Write& entry = result.writes[result.size++];
        entry.aligned_address = aligned;
        std::memcpy(&entry.word, current, sizeof(entry.word));
    }
    return result.size == 2 || result.size == 3;
}
} // namespace anti_aim_patch_plan
