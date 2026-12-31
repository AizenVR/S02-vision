// ================================================================================
// Hardcoded expiration system — no device storage, no network.
// Set the date below (DD/MM/YYYY format) to change when the mod expires.
// ================================================================================

#pragma once
#include <cstdint>
#include <cstdio>
#include <ctime>

namespace license {

// ===== EXPIRY DATE — change day/month/year below =====
#define EXPIRY_DAY   17
#define EXPIRY_MONTH 12   // 1-12
#define EXPIRY_YEAR  2026

// Convert date to epoch at compile time (UTC 00:00:00 of that day)
// Helper: days from 1970-01-01 to Y-M-D (valid for 2000–2099)
inline constexpr int64_t _days_since_epoch(int y, int m, int d) {
    // Adjust for months Jan/Feb (treat as month 13/14 of previous year)
    int ya = (m <= 2) ? y - 1 : y;
    int ma = (m <= 2) ? m + 12 : m;
    // Days from civil date (Rata Die variant)
    int64_t days = 365LL * ya + ya/4 - ya/100 + ya/400
                 + (153*(ma - 3) + 2)/5 + d - 719469;
    return days;
}
inline constexpr int64_t EXPIRY_EPOCH =
    _days_since_epoch(EXPIRY_YEAR, EXPIRY_MONTH, EXPIRY_DAY) * 86400LL;

// Returns seconds remaining, or 0 if expired.
inline int64_t remaining() {
    int64_t now = static_cast<int64_t>(std::time(nullptr));
    int64_t left = EXPIRY_EPOCH - now;
    return left > 0 ? left : 0;
}

inline bool expired() {
    return remaining() <= 0;
}

// Format remaining time into "Xd Xh Xm Xs" or "Expired"
// buf must be at least 64 bytes.
inline void format_remaining(char* buf, int bufsz) {
    int64_t s = remaining();
    if (s <= 0) {
        snprintf(buf, bufsz, "Expired");
        return;
    }
    int64_t d = s / 86400;
    int64_t h = (s % 86400) / 3600;
    int64_t m = (s % 3600) / 60;
    int64_t sec = s % 60;

    if (d > 0)
        snprintf(buf, bufsz, "%lldd %lldh %lldm %llds", (long long)d, (long long)h, (long long)m, (long long)sec);
    else if (h > 0)
        snprintf(buf, bufsz, "%lldh %lldm %llds", (long long)h, (long long)m, (long long)sec);
    else if (m > 0)
        snprintf(buf, bufsz, "%lldm %llds", (long long)m, (long long)sec);
    else
        snprintf(buf, bufsz, "%llds", (long long)sec);
}

} // namespace license
