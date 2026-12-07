#pragma once
// Spielstand des Originals (gamedata/original_save.h) auf eine frisch geladene Sitzung derselben Heldenwahl anwenden
// (docs/module-savegame.md "Spielstände des Originals"). Übernommen werden der Held mit Werten, Inventar, Ausrüstung,
// Leben, Lage und Blickrichtung, die Uhrzeit, Questflags, erledigte Funktionen und Skriptvariablen sowie die
// Kreaturen (game/original_creatures.h). Truhen, Gegenstände am Boden, Türen und Questbuch führt das Paket interact
// (interact/original_world.h).
#include <string>
#include <vector>

#include "gamedata/original_save.h"

namespace sacred::game {

class GameSession;

// false mit deutscher Meldung in error, wenn der Stand nicht zur Sitzung passt; dann ist nichts geändert. notes
// bekommt, was dabei wegfiel.
bool apply_original_save(GameSession& s, const OriginalSave& save, std::vector<std::string>& notes, std::string* error);

}  // namespace sacred::game
