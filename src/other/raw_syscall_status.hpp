#pragma once
#include <cerrno>
#include <cstddef>

// sys::sc6 issues raw Linux syscalls. Unlike libc wrappers, a failed raw
// syscall returns -errno WITHOUT updating the thread-local errno variable.
// Keep this decoder separate so host tests cover the backend decision logic.
namespace raw_syscall_status {
constexpr int error(long result) noexcept {
    return result < 0 && result >= -4095 ? static_cast<int>(-result) : 0;
}
constexpr bool process_gone(long result) noexcept {
    return error(result) == ESRCH;
}
constexpr bool fallback_allowed(long result, std::size_t expected) noexcept {
    return result != static_cast<long>(expected) && !process_gone(result);
}
}
