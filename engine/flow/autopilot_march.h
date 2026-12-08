#pragma once
// Weg über die ganze Karte für den Routenbefehl "march" (docs/durchspielen.md): was ein Spieler auf der Karte sieht,
// nur zum Zielen. Gelaufen wird mit Klicks und der Wegsuche der Sitzung. Er liest eigene Sektoren aus den
// Spieldaten, damit die Planung in der Sitzung nichts lädt, und fragt dieselben Türen und Tore der Skripte ab.
#include <set>
#include <vector>

#include "game/coords.h"

namespace sacred {
class Vfs;
}
namespace sacred::game {
class DoorQuery;
}

namespace sacred::flow {

struct MarchPlan {
    std::vector<game::CellPos> cells;  // vom Nachbarn des Starts bis zur erreichten Zelle
    bool reached = false;              // sonst nur bis zur nächsten erreichbaren Zelle
    game::CellPos end;                 // letzte Zelle des Wegs
    size_t expanded = 0;
};

// Weg von start bis höchstens radius Zellen (Chebyshev) vor goal. avoid: Zellen (y * 6400 + x), die teuer sind,
// weil der Held dort hängen blieb.
MarchPlan plan_march(const Vfs& vfs, const game::DoorQuery* doors, const game::CellPos& start, int goal_x, int goal_y,
                     int radius, const std::set<int>& avoid);

}  // namespace sacred::flow
