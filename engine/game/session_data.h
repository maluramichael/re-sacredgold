#pragma once
// Zugriff der Spielsitzung auf gamedata/gamedata.h ohne die Kopfdateien von engine/world (siehe session_data.cpp).
#include <memory>

#include "game/actors.h"

namespace sacred {
class Vfs;
struct GameData;
}  // namespace sacred

namespace sacred::game {

class RegionKills;

struct GameDataDeleter {
    void operator()(GameData* p) const;
};
GameData* session_load_game_data(const Vfs& vfs);
std::unique_ptr<ActorTypes> session_actor_types(const GameData& gd, double game_speed);
void session_start_region_kills(RegionKills& kills, const GameData& gd);

}  // namespace sacred::game
