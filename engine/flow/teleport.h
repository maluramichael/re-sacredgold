#pragma once
// The Teleporter tab at work (ui/internal_menu.h): the list of flow/places.h from the player's data, and what a jump
// does to a session. Testers only (-cheat-menu); every jump sets the cheat mark.
#include <vector>

#include "assets/vfs.h"
#include "flow/places.h"
#include "game/session.h"

namespace sacred::flow {

// From World/sectors.keyx and the DefPos.bin of every hero's script tree, both campaigns.
std::vector<Place> load_places(const Vfs& vfs);

// Puts the hero on the free spot nearest to the cell. false: there is none, the hero stays.
bool arrive(game::GameSession& s, int x, int y);

// "Everything": all combat arts of the class, level 50, a million gold, full health.
void give_everything(game::GameSession& s);

}  // namespace sacred::flow
