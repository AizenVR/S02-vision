#include "../src/func/health_delta_tracker.hpp"
#include <cassert>
#include <cmath>
#include <vector>

using health_delta_tracker::Sample;
using health_delta_tracker::Tracker;

static Sample sample(int hp, std::int64_t timestamp, std::uint64_t object = 0x100,
                     std::uint32_t id = 7) {
    return {object, id, hp, timestamp, 10.f, 5.f, 20.f};
}

int main() {
    Tracker tracker;
    assert(tracker.consume({sample(100, 1000)}, 1000).empty());
    assert(tracker.consume({sample(100, 1000)}, 1010).empty());
    auto events = tracker.consume({sample(75, 1025)}, 1040);
    assert(events.size() == 1 && events[0].network_id == 7 &&
           events[0].hp_loss == 25 && events[0].x == 10.f);
    assert(tracker.consume({sample(75, 1025)}, 1060).empty());
    assert(tracker.consume({sample(100, 1050)}, 1060).empty());
    assert(tracker.consume({sample(90, 1075, 0x200)}, 1080).empty());
    assert(tracker.consume({sample(85, 1100, 0x200)}, 1110).size() == 1);
    assert(tracker.consume({sample(80, 1150, 0x200)}, 1650).empty()); // stale
    assert(tracker.consume({sample(80, 2400, 0x200)}, 2400).empty()); // missed window
    assert(tracker.consume({sample(110, 2425, 0x200)}, 2430).empty()); // invalid HP
    assert(tracker.consume({sample(60, 2440, 0x200)}, 2450).size() == 1);
    auto invalid = sample(55, 2460, 0x200);
    invalid.x = NAN;
    assert(tracker.consume({invalid}, 2470).empty());
    assert(tracker.consume({sample(50, 2500, 0x200)}, 2510).size() == 1);
    assert(tracker.consume({}, 5000).empty());
    assert(tracker.consume({sample(40, 5001, 0x200)}, 5010).empty());
    tracker.reset();
    assert(tracker.consume({sample(30, 5030, 0x200)}, 5040).empty());
    assert(tracker.consume({sample(29, 5080, 0x200)}, 5080).size() == 1);
    return 0;
}
