#pragma once
#include <cstdint>

// Pure address/metadata validation shared by the runtime and ELF discovery.
// These bounds match the process_vm_readv address validation in memory.hpp.
namespace typeinfo_guard {
    inline constexpr uint64_t kMinClassAddress = 0x100000000ULL;
    inline constexpr uint64_t kMaxClassAddress = 0x0001000000000000ULL;

    inline constexpr bool resolved_class(uint64_t value) {
        return value >= kMinClassAddress && value < kMaxClassAddress &&
               (value & 7ULL) == 0;
    }
    inline constexpr bool metadata_token(uint64_t value) {
        return value != 0 && value < kMinClassAddress &&
               (value >> 29) >= 1 && (value >> 29) <= 7;
    }
    // Only usageType=1 encodes an IL2CPP TypeInfo metadata token.
    // Other metadata usages (e.g. 0x6fa80730, 0x6afcbd6d in the
    // 1.0.181 failure log) cannot identify an Il2CppClass slot.
    inline constexpr bool typeinfo_token(uint64_t value) {
        return value >= 0x20000000ULL && value < 0x40000000ULL;
    }
    enum class State { Unknown, Ready, Pending, Unreadable, Invalid };
    struct Sample {
        uint64_t registry = 0, store = 0, player = 0;
        bool registry_ok = false, store_ok = false, player_ok = false;
    };
    inline constexpr State evaluate(const Sample& s) {
        if (!s.registry_ok || !s.store_ok || !s.player_ok) return State::Unreadable;
        if (s.registry == 0 || s.store == 0 || s.player == 0 ||
            typeinfo_token(s.registry) || typeinfo_token(s.store) || typeinfo_token(s.player))
            return State::Pending;
        if (!resolved_class(s.registry) || !resolved_class(s.store) || !resolved_class(s.player))
            return State::Invalid;
        return State::Ready;
    }
    inline const char* name(State state) {
        switch (state) {
            case State::Ready: return "ready";
            case State::Pending: return "pending";
            case State::Unreadable: return "read-error";
            case State::Invalid: return "invalid-offset-or-layout";
            default: return "unknown";
        }
    }
    inline constexpr bool probe_slot(uint64_t value) {
        return resolved_class(value) || typeinfo_token(value);
    }

    // A numerically plausible class pointer can still target an unmapped
    // address.  The 1.0.165 log incorrectly accepted 0x111600000008 as a
    // klass and spent 28 GiB scanning for that impossible object header.
    // Validate the entire Il2CppClass name-field area before heap scanning.
    template<class Reader>
    inline bool accessible_class(uint64_t value, Reader&& reader) {
        if (!resolved_class(value)) return false;
        uint64_t word = 0;
        if (!reader(value, &word, sizeof(word))) return false;
        if (value > kMaxClassAddress - 0x200) return false;
        return reader(value + 0x188, &word, sizeof(word)) ||
               reader(value + 0x198, &word, sizeof(word));
    }

    template<class Reader>
    inline State evaluate_accessible(const Sample& sample, Reader&& reader) {
        const State state = evaluate(sample);
        if (state != State::Ready) return state;
        return accessible_class(sample.registry, reader) &&
               accessible_class(sample.store, reader) &&
               accessible_class(sample.player, reader)
                   ? State::Ready : State::Invalid;
    }

}
