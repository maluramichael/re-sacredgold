#pragma once
// Der Zustand einer laufenden Sitzung als Änderung für einen Spielstand des Originals (gamedata/original_save_write.h).
// Das Gegenstück zu game/original_load.h: dort kommt der Stand des Originals in die Sitzung, hier geht ihr Zustand an
// die Stellen des Grundstands zurück, die die Engine kennt (docs/module-savegame.md "Spielstände des Originals
// schreiben").
#include <cstdint>
#include <string>
#include <vector>

#include "core/image.h"
#include "gamedata/original_save_write.h"

namespace sacred::game {

class GameSession;

// base ist der Grundstand (Bytes der Datei), aus dem die Sitzung geladen wurde: von ihm kommen Jahr, Monat und Tag des
// Spielkalenders. name und Bild (128 x 96, leer: das des Grundstands bleibt) sind die des neuen Spielstands, unix_time
// die Uhr des Rechners (Sekunden seit 1970, Ortszeit).
// Übernommen werden: Lage, Ebene, Sektor und Blickrichtung des Helden, Leben, Stufe, Erfahrung, Gold, verteilte und
// freie Punkte, Inventar samt Ausrüstung, Rucksackzellen, Werte, Sockeln und Namen, die Uhrzeit des Spielkalenders,
// alle Skriptvariablen, Questflags, erledigte Funktionen und die aufgedeckte Karte. Nicht übernommen (der Grundstand
// behält sie): Fertigkeiten und Künste, Kreaturen, Truhen, Türen, Gegenstände am Boden, Questbuch, Pferd.
// Questflags und erledigte Funktionen stehen nach Index im Stand: nur wenn Quest- und Funktionstabelle des Grundstands
// zum Skriptbaum der Sitzung passen (Zahl, Kennungen, Namen der erledigten), sonst fehlen sie und notes sagt es.
OriginalSaveEdit make_original_edit(const GameSession& s, ByteView base, const std::string& name, int64_t unix_time,
                                    const Image& picture, std::vector<std::string>* notes = nullptr);

}  // namespace sacred::game
