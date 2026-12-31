#pragma once
// Independent feature demand gates for the shared VISION acquisition workers.
#include <algorithm>
#include <cmath>
namespace vision_feature_consumers {
inline bool needs_live_roster(bool esp, bool aim, bool chams) noexcept {
    return esp || aim || chams;
}
inline bool needs_fast_snapshots(bool aim, bool chams) noexcept {
    return aim || chams;
}
inline bool needs_rig(bool skeleton, bool box3d, bool chams,
                      bool aim, bool gameplay_paused) noexcept {
    return skeleton || box3d || chams || (aim && !gameplay_paused);
}
inline float visible_range(float esp, float chams, bool chams_enabled) noexcept {
    if (!std::isfinite(esp) || !std::isfinite(chams)) return 0.f;
    return chams_enabled ? std::max(esp, chams) : esp;
}
} // namespace vision_feature_consumers
