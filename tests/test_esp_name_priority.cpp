#include "../src/game/nickname_priority.hpp"
#include <cassert>
#include <vector>

int main() {
    size_t cursor = 0;
    const std::vector<uint32_t> ids{0x05000001u, 0x06000002u};
    // Only actor 6 has a validated props candidate initially.
    assert(nickname_priority::next(ids, cursor, [](int actor) { return actor == 6; }) == 6);
    // Once actor 6 is verified and actor 5 becomes resolvable, rotate to 5.
    assert(nickname_priority::next(ids, cursor, [](int actor) { return actor == 5; }) == 5);
    assert(nickname_priority::next(ids, cursor, [](int) { return false; }) == 0);
    assert(nickname_priority::next(std::vector<uint32_t>{}, cursor, [](int) { return true; }) == 0);
    cursor=0;
    assert(nickname_priority::next(std::vector<uint32_t>{0x00000001u,0xFF000001u,0x01000001u},
        cursor,[](int) { return true; }) == 1);
}
