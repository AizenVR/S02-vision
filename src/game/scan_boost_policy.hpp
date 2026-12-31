#pragma once

// Startup boost is one-shot. A new, separately bounded round-recovery boost
// is allowed only after a previously verified registry has been invalidated.
namespace scan_boost_policy {
inline bool boost_allowed(bool ever_validated, bool currently_visible) {
    return !ever_validated && !currently_visible;
}
// After a verified process loses its roster, a bounded recovery rate
// takes precedence over the startup boost, but not over safety cooldown.
inline int mode(bool ever_validated, bool visible, bool recovery,
                bool safety, bool startup_boost_window,
                bool round_recovery_boost_window = false) {
    if (safety) return 3;
    // 5 = a single bounded fast recovery after losing a confirmed registry.
    // A normal empty roster alone must not activate the new window.
    if (round_recovery_boost_window && ever_validated && !visible) return 5;
    if (recovery && ever_validated) return 4;
    if (!boost_allowed(ever_validated, visible)) return 2;
    return startup_boost_window ? 0 : 1;
}
}
