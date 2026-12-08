#pragma once
// Die Kreaturen aus einem Spielstand des Originals auf die Population der Sitzung (docs/module-savegame.md "Die
// Welt"). Die Kennungen beider Seiten haben nichts miteinander zu tun, deshalb wird gepaart: die Kreaturen des
// Startskripts über die Reihenfolge ihres Entstehens (Typ und Name), die der Sektorfunktionen über Typ, Name und
// Nähe. Was der Stand nicht mehr hat (getötet, vom Skript entfernt), geht; die Gepaarten stehen, wo sie standen.
#include <cstdint>
#include <string>
#include <vector>

#include "gamedata/original_save.h"

namespace sacred::game {

class GameSession;

// Passt der Namensschlüssel eines Stands zum Namen eines Datensatzes (CreateNPC oder CreateObj 01)?
bool same_name(const std::string& name, uint32_t key);

// Ruft apply_original_save, nachdem die Sektoren um den Helden gelaufen sind. Gepaarte Kreaturen bekommen auch den
// Dialog, den die Dialogtabelle des Queststands ihnen gibt.
void apply_original_creatures(GameSession& s, const OriginalWorld& w, const OriginalQuestState& quests,
                              std::vector<std::string>& notes);

}  // namespace sacred::game
