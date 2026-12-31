#pragma once
#include <cstdint>
namespace render_timing {
struct Sample {
    double display_ms=0, begin_ms=0, submit_ms=0, swap_ms=0;
};
struct Window {
    std::uint64_t count=0;
    Sample total{}, peak{};
    void add(const Sample& s) {
        ++count;
        total.display_ms+=s.display_ms; total.begin_ms+=s.begin_ms;
        total.submit_ms+=s.submit_ms; total.swap_ms+=s.swap_ms;
        if(s.display_ms>peak.display_ms) peak.display_ms=s.display_ms;
        if(s.begin_ms>peak.begin_ms) peak.begin_ms=s.begin_ms;
        if(s.submit_ms>peak.submit_ms) peak.submit_ms=s.submit_ms;
        if(s.swap_ms>peak.swap_ms) peak.swap_ms=s.swap_ms;
    }
    Sample average() const {
        if(!count) return {};
        const double n=static_cast<double>(count);
        return {total.display_ms/n,total.begin_ms/n,total.submit_ms/n,total.swap_ms/n};
    }
    void reset() { *this=Window{}; }
};
}
