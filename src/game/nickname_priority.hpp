#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace nickname_priority {
// Return one live actor that still needs validation. No guessed player names.
template<class NeedsRefresh>
int next(const std::vector<uint32_t>& net_ids, size_t& cursor, NeedsRefresh&& needs_refresh) {
    if (net_ids.empty()) return 0;
    for (size_t i = 0; i < net_ids.size(); ++i) {
        const int actor = static_cast<int>(net_ids[cursor++ % net_ids.size()] >> 24);
        if (actor >= 1 && actor <= 64 && needs_refresh(actor)) return actor;
    }
    return 0;
}
} // namespace nickname_priority
