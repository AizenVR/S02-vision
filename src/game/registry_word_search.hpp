#pragma once

// Visits every aligned 64-bit word in a successful remote read, including
// the final word in a chunk. A failed bulk read must supply an explicit
// per-page success mask; bytes from failed pages are never inspected.

#include <cstddef>
#include <cstdint>
#include <limits>

namespace registry_word_search {

template<class Visitor>
bool visit(std::uint64_t base, const std::uint64_t* words,
           std::size_t count, std::uint64_t expected,
           const std::uint8_t* readable_pages, std::size_t page_count,
           std::size_t page_size, Visitor&& visitor) {
    if (!words || !count || !expected || (base & 7) ||
        (readable_pages && (!page_count || page_size < 8 || (page_size & 7))) ||
        count > ((std::numeric_limits<std::uint64_t>::max)() - base) / 8)
        return false;
    for (std::size_t i = 0; i < count; ++i) {
        if (readable_pages) {
            const std::size_t page = (i * 8) / page_size;
            if (page >= page_count || !readable_pages[page]) continue;
        }
        if (words[i] == expected && visitor(base + i * 8)) return true;
    }
    return false;
}

} // namespace registry_word_search
