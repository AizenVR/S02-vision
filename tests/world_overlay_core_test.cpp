#include "../src/game/world_overlay_core.hpp"
#include <cassert>
#include <cmath>
#include <limits>
#include <string>

int main() {
    using namespace world_overlay_core;
    std::string label;
    BombObservation bomb{BombPhase::Planted, 14.25f, -1.f, 2000, 3};
    assert(bomb_label(bomb, 3, 2200, label) && label == "Bomba: 14.2s");
    assert(!bomb_label(bomb, 4, 2200, label) && label.empty());
    assert(!bomb_label(bomb, 3, 2600, label));
    bomb.seconds_left = std::numeric_limits<float>::infinity();
    assert(!bomb_label(bomb, 3, 2200, label));
    bomb.phase = BombPhase::Defusing;
    bomb.defuse_left = 4.5f;
    assert(bomb_label(bomb, 3, 2200, label) && label == "Desarmando: 4.5s");
    bomb.phase = BombPhase::Unknown;
    assert(!bomb_label(bomb, 3, 2200, label));
    bomb.phase = BombPhase::Planting;
    assert(bomb_label(bomb, 3, 2200, label) && label == "Plantando");
    return 0;
}
