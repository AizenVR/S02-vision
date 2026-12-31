#include "../src/ui/chat_interval.hpp"
#include <cassert>
#include <cmath>
#include <string>

int main() {
    using namespace chat_interval;
    assert(seconds(0.f) == 10.f);
    assert(seconds(9.9f) == 10.f);
    assert(seconds(15.f) == 15.f);
    assert(seconds(999.f) == 120.f);
    assert(seconds(NAN) == 15.f);
    assert(milliseconds(1.f) == 10000);
    assert(milliseconds(10.f) == 10000);
    assert(milliseconds(20.5f) == 20500);
    assert(normalize_config("chat.interval=0\nname=test\n").find("chat.interval=10\n") == 0);
    return 0;
}
