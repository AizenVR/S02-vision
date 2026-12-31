#pragma once
// Pure non-blocking gesture schedule. Elapsed time is milliseconds and step
// is the number of motion packets already sent (0..steps). No OS dependency.
namespace aim_touch_schedule {
enum class Action { Wait, Move, Release, Abort };
inline Action next(int step, long long elapsed_ms,
                   int steps, int step_delay_ms, int max_age_ms) noexcept {
    if (steps < 1 || step_delay_ms < 1 || max_age_ms <= (steps + 1) * step_delay_ms ||
        step < 0 || step > steps || elapsed_ms < 0 || elapsed_ms > max_age_ms)
        return Action::Abort;
    if (step < steps && elapsed_ms >= (step + 1) * step_delay_ms)
        return Action::Move;
    if (step == steps && elapsed_ms >= (steps + 1) * step_delay_ms)
        return Action::Release;
    return Action::Wait;
}
} // namespace aim_touch_schedule
