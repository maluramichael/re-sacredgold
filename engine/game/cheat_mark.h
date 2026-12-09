#pragma once
// Cheat-Marke im Spielstand (#3747, docs/module-hud.md "Cheats im internen Menü"): ein eigener, freiwilliger Abschnitt
// "CHT1". Er steht nur in Ständen einer Partie, in der ein Cheat gewirkt hat (GameSession::cheated). Stände ohne ihn
// gelten als sauber, die Version des Formats (kSaveVersion) bleibt gleich: ältere Engines überspringen den Abschnitt.
// Spätere Erfolge (#3344) lesen die Marke mit cheat_mark_in und zählen so eine Partie nicht.
#include "core/bytes.h"
#include "game/savegame.h"

namespace sacred::game {

constexpr uint32_t kCheatSaveTag = save_tag('C', 'H', 'T', '1');

// Der Abschnitt für save_session (extra).
SaveSection cheat_mark_section();
// Trägt der Stand die Marke? Liest nur den Abschnitt, lädt keine Sitzung; false auch bei kaputtem Abschnitt.
bool cheat_mark_in(ByteView save);

}  // namespace sacred::game
