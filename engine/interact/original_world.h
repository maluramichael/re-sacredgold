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

namespace sacred::interact {

class Interaction;

// Setzt voraus, dass der Stand schon auf die Sitzung angewendet ist. notes bekommt, was dabei wegfiel.
void apply_original_world(game::GameSession& s, Interaction& in, const OriginalSave& save,
                          std::vector<std::string>& notes);

}  // namespace sacred::interact
