#pragma once
// Der Teil der Welt aus einem Spielstand des Originals, den interact::Interaction führt (docs/module-savegame.md
// "Spielstände des Originals"): geleerte Behälter, Gegenstände am Boden, Türen, Questbuch mit Kompass und die Bilder
// der Dialoge. Nach game::apply_original_save und interact::drop_pending rufen.
#include <string>
#include <vector>

#include "gamedata/original_save.h"

namespace sacred::game {
class GameSession;
}
namespace sacred::script {
class ScriptTree;
}

namespace sacred::interact {

class Interaction;

// Bringt der Stand alles zurück, was diese Funktion eines aufgehobenen Gegenstands (41) tut? Folgt CallFunktion.
bool take_restored(const script::ScriptTree& tree, const std::string& function, int depth = 0);

// Setzt voraus, dass der Stand schon auf die Sitzung angewendet ist. notes bekommt, was dabei wegfiel.
void apply_original_world(game::GameSession& s, Interaction& in, const OriginalSave& save,
                          std::vector<std::string>& notes);

}  // namespace sacred::interact
