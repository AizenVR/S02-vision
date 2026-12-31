#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

// Page-safe read recovery for remote, changing mappings. A large read may
// fail because of a single inaccessible page. Retry 32-KiB groups first;
// only split failed groups into pages. Failed bytes are never inspected.
namespace registry_smart_read {

struct Result {
    bool complete = false;
    std::size_t readable_pages = 0;
    std::size_t unreadable_pages = 0;
    std::size_t requests = 0;
};

template<class Read>
Result read(std::uint64_t address, void* data, std::size_t bytes,
            std::uint8_t* readable, std::size_t mask_capacity, Read&& remote,
            std::size_t page_bytes = 4096, std::size_t group_bytes = 32 * 1024) {
    Result result{};
    if (!data || !readable || !bytes || !page_bytes ||
        group_bytes < page_bytes || group_bytes % page_bytes) return result;
    const std::size_t page_count = 1 + (bytes - 1) / page_bytes;
    if (mask_capacity < page_count) return result;
    std::fill(readable, readable + page_count, std::uint8_t{0});
    auto* destination = static_cast<std::uint8_t*>(data);
    ++result.requests;
    if (remote(address, destination, bytes)) {
        std::fill(readable, readable + page_count, std::uint8_t{1});
        result.complete = true;
        result.readable_pages = page_count;
        return result;
    }
    for (std::size_t group = 0; group < bytes; group += group_bytes) {
        const std::size_t length = std::min(group_bytes, bytes - group);
        ++result.requests;
        if (remote(address + group, destination + group, length)) {
            const auto first_page = group / page_bytes;
            const auto pages = 1 + (length - 1) / page_bytes;
            std::fill(readable + first_page, readable + first_page + pages, std::uint8_t{1});
            result.readable_pages += pages;
            continue;
        }
        for (std::size_t part = 0; part < length; part += page_bytes) {
            const std::size_t take = std::min(page_bytes, length - part);
            const std::size_t index = (group + part) / page_bytes;
            ++result.requests;
            if (remote(address + group + part, destination + group + part, take)) {
                readable[index] = 1;
                ++result.readable_pages;
            } else {
                ++result.unreadable_pages;
            }
        }
    }
    return result;
}
} // namespace registry_smart_read
