#pragma once

// Pure target ranking: compare only candidates that have already passed
// team, health, distance, visibility, and FOV gates in combat.cpp.
namespace aim_priority {
struct Score {
    float primary;
    float secondary;
    float tertiary;
};

inline Score score(int mode, float angle, int health, float distance) {
    switch (mode) {
        case 1: return {float(health), angle, distance};  // lowest HP first
        case 2: return {distance, angle, float(health)};  // closest first
        default: return {angle, distance, float(health)}; // centered first
    }
}

inline bool better(Score candidate, Score incumbent) {
    if (candidate.primary != incumbent.primary)
        return candidate.primary < incumbent.primary;
    if (candidate.secondary != incumbent.secondary)
        return candidate.secondary < incumbent.secondary;
    return candidate.tertiary < incumbent.tertiary;
}
} // namespace aim_priority
