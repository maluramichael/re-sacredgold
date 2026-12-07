#pragma once
// Wegsuche der Exe (PathOptions::exe_search), an Sacred.exe 2.28 gelesen und gegen Wege im Speicher des laufenden
// Originals geprüft (docs/module-game.md "Wegsuche des Originals"):
//   0x4FABE0  gerade Linie mit Zweidrittel-Regel, Marken im Suchraster, Weitergehen bis zum Zählstand 4 und das
//             5 x 5-Quadrat um den Läufer, das um die weitergegangenen Schritte versetzt prüft (Fehler der Exe)
//   0x4F8AF0  Suche in Generationen (0x4F9410 für breite Läufer), 0x4F9F20 Rückweg, 0x4FB44A ohne Weg
#include "game/path.h"

namespace sacred::game {

// goal: Zielzelle nach dem Teilziel (floor >= 0), goal_in: das übergebene Ziel (für die Linie ohne Weg).
// Füllt p.found, p.straight, p.partial, p.goal, p.cells, p.cost und p.expanded.
void exe_find_way(Terrain& t, const CellPos& start, const CellPos& goal, const CellPos& goal_in, const PathOptions& opt,
                  Path& p);

}  // namespace sacred::game
