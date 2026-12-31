#include "../src/game/skin_selection_store.hpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <set>
int main() {
    using namespace skin_selection_store;
    std::set<int> seen;
    for (const auto& item : skin_catalog::entries) assert(seen.insert(item.id).second);
    for (const auto& item : curtis_skin_ids::extra) {
        assert(seen.insert(item.id).second);
        assert(curtis_skin_ids::compatible(item.weapon, item.id) && !curtis_skin_ids::compatible((item.weapon%127)+1, item.id));
        assert(valid_weapon_skin(item.weapon, item.id));
    }
    assert(curtis_skin_ids::find(305)==nullptr); // ScorpionCase is not a knife
    assert(curtis_skin_ids::find(1101)==nullptr); // sticker, not a skin
    assert(curtis_skin_ids::find(44002)!=nullptr); // AKR Treasure Hunter
    assert(curtis_skin_ids::find(72003)!=nullptr); // Karambit Gold
    assert(curtis_skin_ids::find(240329)!=nullptr); // New Desert Eagle JadeStone
    assert(curtis_skin_ids::extra[0].id > 10000);
    Selection choices{};
    choices.weapons[15]=240329;
    choices.weapons[70]=72003;
    assert(valid(choices));
    const auto encoded=encode(choices);
    Selection roundtrip{};
    assert(decode(encoded,roundtrip));
    assert(roundtrip.weapons==choices.weapons);
    assert(!valid_weapon_skin(43,240329));
    assert(!valid_weapon_skin(70,305));
    const char* dir="/tmp/vision_skin_262_test";
    std::filesystem::remove_all(dir);
    assert(setenv("VISION_SKIN_DIR",dir,1)==0);
    assert(write(choices));
    Selection readback{};
    assert(read(readback));
    assert(readback.weapons==choices.weapons);
    std::filesystem::remove_all(dir);
    std::printf("skin catalogue and selection store: PASS (%zu entries, %zu additions)\n",
                seen.size(),std::size(curtis_skin_ids::extra));
}
