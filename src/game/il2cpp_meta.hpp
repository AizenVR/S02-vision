#pragma once

// External, READ-ONLY IL2CPP metadata inspection for the AL overlay.
// Adapted from the supplied in-process il2cpp_meta.hpp, not copied verbatim:
// this project runs in another PID and cannot call target IL2CPP exports via
// dlsym, dlopen, or by jumping to game RVAs. Addresses returned here are
// remote addresses, NEVER local function pointers.
//
// This helper reads the target TypeInfo metadata usage table and bounded
// Il2CppClass/FieldInfo descriptors. It neither calls into the game nor writes
// remote memory. Do not use this as a replacement for pitch input discovery.

#include <array>
#include <cstddef>
#include <mutex>
#include <cstdint>
#include <limits>
#include <string>
#include "typeinfo_guard.hpp"

namespace astra::il2cpp_meta {

enum class SlotState : std::uint8_t {
    Unreadable, Pending, Resolved, Invalid
};

struct Slot {
    std::uint64_t raw = 0;
    std::uint64_t klass = 0;
    SlotState state = SlotState::Unreadable;
};

// Reader signature: bool(uint64_t remoteAddress, void* destination, size_t size)
// Reading the slot once prevents unrelated samples from different frames.
template <typename Reader>
inline Slot typeinfo_slot(std::uint64_t library_base, std::uint64_t rva, Reader&& reader) {
    Slot result{};
    if (!library_base || !rva || rva > (std::numeric_limits<std::uint64_t>::max)() - library_base ||
        !reader(library_base + rva, &result.raw, sizeof(result.raw))) {
        return result;
    }
    if (typeinfo_guard::resolved_class(result.raw)) {
        result.klass = result.raw;
        result.state = SlotState::Resolved;
    } else if (!result.raw || typeinfo_guard::metadata_token(result.raw)) {
        result.state = SlotState::Pending;
    } else {
        result.state = SlotState::Invalid;
    }
    return result;
}

template <typename Reader>
inline std::uint64_t class_at(std::uint64_t library_base, std::uint64_t rva, Reader&& reader) {
    return typeinfo_slot(library_base, rva, reader).klass;
}

// Metadata caching is separate from game-state snapshots. A resolved TypeInfo
// address is immutable within one IL2CPP library/memory epoch; unresolved slots
// must be retried because IL2CPP replaces their tokens during initialization.
// No remote objects, player coordinates, transforms or render frames are cached.
inline constexpr std::size_t kTypeInfoCacheCapacity = 64;
inline constexpr std::uint64_t kPendingRetryMs = 100;

struct Session {
    int pid = -1;
    std::uint64_t base = 0;
    std::uint64_t epoch = 0;
    bool operator==(const Session& rhs) const {
        return pid == rhs.pid && base == rhs.base && epoch == rhs.epoch;
    }
};

struct CacheStats {
    std::uint64_t remote_reads = 0;
    std::uint64_t hits = 0;
    std::uint64_t pending_skips = 0;
    std::uint64_t invalidations = 0;
    std::size_t entries = 0;
};

class TypeInfoCache {
    struct Entry {
        std::uint64_t rva = 0;
        std::uint64_t klass = 0;
        std::uint64_t checked_at_ms = 0;
        SlotState state = SlotState::Unreadable;
    };
    mutable std::mutex mutex_;
    Session session_{};
    bool initialized_ = false;
    std::uint64_t generation_ = 0;
    std::array<Entry, kTypeInfoCacheCapacity> entries_{};
    std::size_t count_ = 0;
    std::size_t next_evict_ = 0;
    CacheStats stats_{};
public:
    void clear() {
        std::lock_guard<std::mutex> lock(mutex_);
        count_ = next_evict_ = 0;
        initialized_ = false;
        ++generation_;
        stats_.entries = 0;
        ++stats_.invalidations;
    }

    CacheStats stats() const {
        std::lock_guard<std::mutex> lock(mutex_);
        auto result = stats_;
        result.entries = count_;
        return result;
    }

    template <typename Reader>
    std::uint64_t resolve(const Session& session, std::uint64_t rva,
                          std::uint64_t now_ms, Reader&& reader) {
        if (session.pid <= 0 || !session.base || !rva) return 0;
        std::uint64_t read_generation = 0;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!initialized_ || !(session == session_)) {
                if (initialized_) ++stats_.invalidations;
                session_ = session;
                initialized_ = true;
                ++generation_;
                count_ = next_evict_ = 0;
            }
            for (std::size_t i = 0; i < count_; ++i) {
                const auto& entry = entries_[i];
                if (entry.rva != rva) continue;
                if (entry.state == SlotState::Resolved) {
                    ++stats_.hits;
                    return entry.klass;
                }
                if (entry.state == SlotState::Pending &&
                    now_ms >= entry.checked_at_ms &&
                    now_ms - entry.checked_at_ms < kPendingRetryMs) {
                    ++stats_.pending_skips;
                    return 0;
                }
                break;
            }
            ++stats_.remote_reads;
            read_generation = generation_;
        }
        // The remote read can block inside the kernel. NEVER hold the shared
        // cache lock across this call: the UI must still hit resolved entries
        // even when a worker is waiting on the game's address space.
        const auto slot = typeinfo_slot(session.base, rva, reader);
        std::lock_guard<std::mutex> lock(mutex_);
        // A process remap or cache clear while reading invalidates the result.
        if (!initialized_ || !(session == session_) ||
            generation_ != read_generation) return 0;
        for (std::size_t i = 0; i < count_; ++i) {
            auto& entry = entries_[i];
            if (entry.rva != rva) continue;
            // Concurrent workers must not replace an already resolved class
            // with an older or failed sample.
            if (entry.state == SlotState::Resolved) return entry.klass;
            entry.klass = slot.klass;
            entry.state = slot.state;
            entry.checked_at_ms = now_ms;
            return slot.klass;
        }
        // Bounded capacity prevents growth from dynamic or corrupt RVAs.
        Entry next{rva, slot.klass, now_ms, slot.state};
        if (count_ < entries_.size()) entries_[count_++] = next;
        else {
            entries_[next_evict_] = next;
            next_evict_ = (next_evict_ + 1) % entries_.size();
        }
        return slot.klass;
    }
};

// The memory layout is supplied by the authoritative project offsets; do not
// try a stock IL2CPP field layout or guess a v24 class-name offset.
template <typename Reader>
inline bool remote_string(std::uint64_t address, std::string& out, Reader&& reader,
                          bool allow_empty = false, std::size_t limit = 64) {
    out.clear();
    // C strings are byte-addressable and may begin at an unaligned address.
    // Only Il2CppClass/metadata pointers require 8-byte alignment.  In the
    // 1.0.151 runtime log the class-name pointer ended in 0x...20a, which
    // the old resolved_class() guard rejected before a single remote read.
    if (address < typeinfo_guard::kMinClassAddress ||
        address >= typeinfo_guard::kMaxClassAddress ||
        limit == 0 || limit > 128) return false;
    for (std::size_t i = 0; i < limit; ++i) {
        if (address > (std::numeric_limits<std::uint64_t>::max)() - i) return false;
        char ch = 0;
        if (!reader(address + i, &ch, 1)) return false;
        if (!ch) return allow_empty || !out.empty();
        const auto value = static_cast<unsigned char>(ch);
        if (value < 0x20 || value > 0x7e) return false;
        out.push_back(ch);
    }
    out.clear();
    return false; // no NUL inside the configured bound
}

struct Identity {
    std::uint64_t klass = 0;
    std::string name;
    std::string namespace_hint;
};

template <typename Reader>
inline bool class_identity(std::uint64_t klass, std::uint64_t name_offset,
                           std::uint64_t namespace_offset, Reader&& reader, Identity& out) {
    out = {};
    if (!typeinfo_guard::resolved_class(klass)) return false;
    if (klass > (std::numeric_limits<std::uint64_t>::max)() - name_offset ||
        klass > (std::numeric_limits<std::uint64_t>::max)() - namespace_offset) return false;
    std::uint64_t name_ptr = 0;
    if (!reader(klass + name_offset, &name_ptr, sizeof(name_ptr)) ||
        !remote_string(name_ptr, out.name, reader)) return false;
    std::uint64_t ns_ptr = 0;
    if (reader(klass + namespace_offset, &ns_ptr, sizeof(ns_ptr))) {
        // Some versions expose the image namespace table instead of the
        // exact class namespace. Keep it as a hint, not a validation gate.
        remote_string(ns_ptr, out.namespace_hint, reader, true);
    }
    out.klass = klass;
    return true;
}

// The donor's FieldInfo layout is only a candidate for this exact build.
// Return an offset only when a caller already has a validated remote FieldInfo
// address and the field's name matches. No field discovery is attempted here.
template <typename Reader>
inline bool verified_field_offset(std::uint64_t field_info, const char* expected_name,
                                  std::uint64_t name_offset, std::uint64_t offset_offset,
                                  Reader&& reader, std::int32_t& value) {
    if (!expected_name || !typeinfo_guard::resolved_class(field_info)) return false;
    if (field_info > (std::numeric_limits<std::uint64_t>::max)() - name_offset ||
        field_info > (std::numeric_limits<std::uint64_t>::max)() - offset_offset) return false;
    std::uint64_t name_ptr = 0;
    if (!reader(field_info + name_offset, &name_ptr, sizeof(name_ptr))) return false;
    std::string name;
    if (!remote_string(name_ptr, name, reader) || name != expected_name) return false;
    std::int32_t found = 0;
    if (!reader(field_info + offset_offset, &found, sizeof(found)) || found < 0) return false;
    value = found;
    return true;
}

} // namespace astra::il2cpp_meta
