#pragma once

// Adapted from S's 120-sample rolling frame metrics. Every counter is written
// only by the UI thread; worker timings arrive through immutable results.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>

namespace frame_metrics {
using clock = std::chrono::steady_clock;
struct Counter {
    std::array<double, 120> values{};
    size_t cursor{}, count{};
    double sum{};
    void add(double milliseconds) noexcept {
        if (!std::isfinite(milliseconds) || milliseconds < 0. || milliseconds > 10000.) return;
        sum -= values[cursor];
        values[cursor] = milliseconds;
        sum += milliseconds;
        cursor = (cursor + 1) % values.size();
        count = std::min(count + 1, values.size());
    }
    double average() const noexcept { return count ? sum / double(count) : 0.; }
    double peak() const noexcept {
        return *std::max_element(values.begin(), values.end());
    }
    void reset() noexcept { *this = {}; }
};
inline double elapsed(clock::time_point start) noexcept {
    return std::chrono::duration<double, std::milli>(clock::now() - start).count();
}
}  // namespace frame_metrics
