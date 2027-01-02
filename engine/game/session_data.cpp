// Teile der Spielsitzung, die gamedata/gamedata.h brauchen. Getrennt von session.cpp, damit session.h die Tabellen
// nur vorwärts nennt (kurze Übersetzung der Pakete, die die Sitzung einbinden).
#include "game/session_data.h"

#include "assets/vfs.h"
#include "game/region_kills.h"
#include "gamedata/gamedata.h"

namespace sacred::game {

GameData* session_load_game_data(const Vfs& vfs) {
    return new GameData(GameData::load(vfs));
}

void GameDataDeleter::operator()(GameData* p) const {
    delete p;
}

std::unique_ptr<ActorTypes> session_actor_types(const GameData& gd, double game_speed) {
    return std::make_unique<ActorTypes>(gd.items, gd.creatures, game_speed);
}

void session_start_region_kills(RegionKills& kills, const GameData& gd) {
    kills.start(gd.balance.regions);
}

}  // namespace sacred::game
