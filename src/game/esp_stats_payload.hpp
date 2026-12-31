#pragma once
// One bounded, contiguous read per live stats object: class pointer and HP
// belong to the same managed allocation. A partial or wrong-class read never
// becomes a fresh ESP health sample.
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace esp_stats_payload {
template<std::size_t HpOffset>
using Bytes = std::array<std::uint8_t, HpOffset + 3 * sizeof(std::uint16_t)>;

template<std::size_t HpOffset>
inline bool decode(const Bytes<HpOffset>& bytes, std::uint64_t expected_class,
                   int& health) noexcept {
    static_assert(HpOffset >= sizeof(std::uint64_t),
                  "Stats HP overlaps the managed object header");
    static_assert(HpOffset <= 128, "Unbounded managed stats payload");
    if (!expected_class) return false;
    std::uint64_t actual_class{};
    std::uint16_t hp[3]{};
    std::memcpy(&actual_class, bytes.data(), sizeof(actual_class));
    std::memcpy(hp, bytes.data() + HpOffset, sizeof(hp));
    if (actual_class != expected_class || !hp[2] || hp[2] > 10000 || hp[0] > hp[2])
        return false;
    health = hp[0];
    return true;
}
}
