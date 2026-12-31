#pragma once
namespace name_prefetch_policy {
// Name discovery is data collection, independent from optional ESP drawings.
inline bool keep_collecting(bool any_esp_drawn, bool aim_enabled) {
    (void)any_esp_drawn;
    (void)aim_enabled;
    return true;
}
inline bool background_only(bool any_esp_drawn, bool aim_enabled) {
    return !any_esp_drawn && !aim_enabled;
}
inline long long discovery_interval(bool background, bool aim, bool dead, bool unknown) {
    return background ? 850 : dead ? 750 : unknown ? 300 : aim ? 150 : 220;
}
inline bool can_resolve(long long now, long long last_lookup) {
    return now - last_lookup >= 350;
}
inline bool can_sample_remote(bool pid_in_grace) {
    return !pid_in_grace;
}
} // namespace name_prefetch_policy
