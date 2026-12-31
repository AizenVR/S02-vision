#pragma once
// The network converter may serialize a command clone whose nonserialized
// hmx.znsc sequence field is zero. Bind those copies to the live local
// sequence published after a verified local-command snapshot, with a finite
// per-sequence budget so a stopped publisher cannot transform indefinitely.
// Freestanding: included by the AArch64 payload with -nostdinc.
namespace anti_aim_token_gate {
using u32 = unsigned;
constexpr u32 kDeadlineAhead = 10;
constexpr u32 kZeroTokenBudget = 24;
struct State { u32 active{}, uses{}; };
enum class Result : unsigned char { Accepted, InvalidWindow, Exhausted };
inline Result resolve(u32 packet_token, u32 epoch, u32 deadline,
                      State& state, u32& effective) noexcept {
    effective = 0;
    if (!epoch || deadline < kDeadlineAhead) return Result::InvalidWindow;
    const u32 local_token = deadline - kDeadlineAhead;
    if (static_cast<int>(local_token - epoch) < 0) return Result::InvalidWindow;
    if (packet_token != 0) {
        if (static_cast<int>(packet_token - epoch) < 0 ||
            static_cast<int>(deadline - packet_token) < 0)
            return Result::InvalidWindow;
        effective = packet_token;
        return Result::Accepted;
    }
    if (state.active != local_token) {
        state.active = local_token;
        state.uses = 0;
    }
    if (state.uses >= kZeroTokenBudget) return Result::Exhausted;
    ++state.uses;
    effective = local_token;
    return Result::Accepted;
}
} // namespace anti_aim_token_gate
