// Teile der Spielsitzung, die gamedata/gamedata.h brauchen. Getrennt von session.cpp, weil gamedata/items.h und
// world/tables.h (über game/sector_store.h) beide eine Struktur sacred::ItemType bestimmen und nicht in dieselbe
// Übersetzungseinheit dürfen.
#include "game/session_data.h"

#include "assets/vfs.h"
#include "gamedata/gamedata.h"

namespace sacred::game {

GameData* session_load_game_data(const Vfs& vfs) { return new GameData(GameData::load(vfs)); }

void GameDataDeleter::operator()(GameData* p) const { delete p; }

std::unique_ptr<ActorTypes> session_actor_types(const GameData& gd, double game_speed) {
    return std::make_unique<ActorTypes>(gd.items, gd.creatures, game_speed);
}

}  // namespace sacred::game
