#pragma once
#include "../game/skin_selection_store.hpp"
#include <cstdint>
#include <string>
namespace curtis_skins {
void choose(int weapon, int skin);
void reset_choices();
void load_profile_choices(const skin_selection_store::Selection& selections);
void on_tick(bool game_focused);
void disable();
std::string status();
} // namespace curtis_skins
