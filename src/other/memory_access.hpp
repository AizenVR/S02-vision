#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

// Typed, error-reporting facade for the project's existing memory backends.
// The caller supplies the read/write functions, so the module is testable
// without depending on a particular Linux syscall or process.
namespace memory_access {

using ReadCallback = bool (*)(uint64_t address, void* out, size_t bytes);
using WriteCallback = bool (*)(uint64_t address, const void* data, size_t bytes);

inline bool valid_span(uint64_t address, size_t bytes) noexcept {
    return address >= 0x1000 && bytes != 0 && bytes <= 8 * 1024 * 1024 &&
           address <= UINT64_MAX - bytes;
}

class Access {
public:
    constexpr Access(ReadCallback read_fn, WriteCallback write_fn) noexcept
        : read_fn_(read_fn), write_fn_(write_fn) {}

    bool read_bytes(uint64_t address, void* out, size_t bytes) const noexcept {
        if (!out || !read_fn_ || !valid_span(address, bytes)) return false;
        return read_fn_(address, out, bytes);
    }

    bool write_bytes(uint64_t address, const void* data, size_t bytes) const noexcept {
        if (!data || !write_fn_ || !valid_span(address, bytes)) return false;
        return write_fn_(address, data, bytes);
    }

    template <typename T>
    bool read(uint64_t address, T& value) const noexcept {
        static_assert(std::is_trivially_copyable<T>::value, "Memory value must be trivially copyable");
        T candidate{};
        if (!read_bytes(address, &candidate, sizeof(candidate))) {
            value = T{};
            return false;
        }
        value = candidate;
        return true;
    }

    template <typename T>
    bool write(uint64_t address, const T& value) const noexcept {
        static_assert(std::is_trivially_copyable<T>::value, "Memory value must be trivially copyable");
        return write_bytes(address, &value, sizeof(value));
    }

private:
    ReadCallback read_fn_;
    WriteCallback write_fn_;
};

} // namespace memory_access
