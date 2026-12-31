#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

// Recover candidate objects from readable portions of a previously validated
// heap. A changing mapping can cause a large remote read to fail even when
// almost all pages in it remain accessible.
namespace registry_region_search {

struct Result {
    std::uint64_t found = 0;
    std::size_t chunks_read = 0;
    std::size_t pages_recovered = 0;
    std::size_t pages_unreadable = 0;
};

template <typename Read, typename Accept>
Result find(std::uint64_t begin, std::size_t bytes, std::uint64_t class_ptr,
            Read&& read, Accept&& accept) {
    Result result{};
    if (!class_ptr || (begin & 7) || bytes < sizeof(std::uint64_t)) return result;
    constexpr std::size_t kChunk = 256 * 1024;
    constexpr std::size_t kPage = 4096;
    const std::size_t aligned_bytes = bytes & ~std::size_t(7);
    std::vector<std::uint64_t> words;
    for (std::size_t off = 0; off < aligned_bytes; off += kChunk) {
        const std::size_t length = std::min(kChunk, aligned_bytes - off);
        words.assign(length / sizeof(std::uint64_t), 0);
        const std::uint64_t address = begin + off;
        const bool whole = read(address, words.data(), length);
        if (whole) ++result.chunks_read;
        if (!whole) {
            // Never interpret a partially written/failed bulk-read buffer.
            // Recover only pages that can be read independently.
            for (std::size_t page = 0; page < length; page += kPage) {
                const std::size_t page_size = std::min(kPage, length - page);
                const bool ok = read(address + page,
                    reinterpret_cast<unsigned char*>(words.data()) + page, page_size);
                if (!ok) {
                    ++result.pages_unreadable;
                    continue;
                }
                ++result.pages_recovered;
                for (std::size_t i = page / 8; i < (page + page_size) / 8; ++i) {
                    if (words[i] == class_ptr && accept(address + i * 8)) {
                        result.found = address + i * 8;
                        return result;
                    }
                }
            }
            continue;
        }
        for (std::size_t i = 0; i < words.size(); ++i) {
            if (words[i] == class_ptr && accept(address + i * 8)) {
                result.found = address + i * 8;
                return result;
            }
        }
    }
    return result;
}
} // namespace registry_region_search
