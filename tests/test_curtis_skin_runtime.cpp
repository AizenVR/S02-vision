#include "../src/func/curtis_skins.cpp"
#include <cassert>
#include <cstdio>
namespace visuals { uint64_t local_player_address() { return 0; } }
int main() {
    proc::pid=-1; proc::lib=0;
    cfg::skins::enabled=true;
    curtis_skins::choose(44,44002);
    assert(curtis_skins::choice(44)==44002);
    curtis_skins::choose(43,44002); // incompatible weapon must not apply
    assert(curtis_skins::choice(43)==0);
    curtis_skins::on_tick(true);
    assert(curtis_skins::status().find("aguardando")!=std::string::npos);
    curtis_skins::reset_choices();
    assert(curtis_skins::choice(44)==0);
    curtis_skins::disable();
    assert(!cfg::skins::enabled);
    std::puts("curtis skin runtime guards: PASS");
}
