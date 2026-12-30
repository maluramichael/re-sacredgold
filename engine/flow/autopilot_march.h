#pragma once
// Weg über die ganze Karte für den Routenbefehl "march" (docs/durchspielen.md): was ein Spieler auf der Karte sieht,
// nur zum Zielen. Gelaufen wird mit Klicks und der Wegsuche der Sitzung. Er liest eigene Sektoren aus den
// Spieldaten, damit die Planung in der Sitzung nichts lädt, und fragt dieselben Türen und Tore der Skripte ab.
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "game/coords.h"
#include "game/terrain.h"

namespace sacred {
class Vfs;
}
namespace sacred::game {
class GameSession;
}
namespace sacred::interact {
class Interaction;
}

namespace sacred::flow {

// Die Türen für die Planung: wie das Spiel, nur dass eine geschlossene Tür, die der Held mit einem Klick öffnen
// kann (Objekt mit Auslöser, nicht gesperrt), kein Hindernis ist.
class MarchDoors final : public game::DoorQuery {
public:
    MarchDoors(const game::GameSession& s, const interact::Interaction& in);
    int door_state(int cx, int cy, int floor) const override;
    // Kennung der noch geschlossenen Tür, deren Auslöser diese Zelle hält, 0 ohne.
    uint32_t closed_door(int cx, int cy) const;
    // Liegt die Zelle in einer Fläche, deren Skript den Helden versetzt (Befehl 46 ohne Namen)?
    bool teleports(const game::CellPos& c) const;
    // The nearest such cell within reach cells of c.
    bool portal_near(const game::CellPos& c, int reach, game::CellPos& out) const;
    // Dieselbe Fläche wie die Zelle (x, y) auf diesem Stockwerk: das Ziel liegt in ihr, er will hinein.
    bool same_box(const game::CellPos& c, int x, int y) const;

private:
    const game::GameSession& s_;
    const interact::Interaction& in_;
    mutable std::map<std::string, bool> teleport_names_;
    const game::DoorQuery* base_;
    std::map<std::pair<int, int>, uint32_t> openable_;
};

// Cells a careful march keeps away from enemies: one who runs wakes them up to 400 units (7.5 cells) away, one who
// stops to fight up to 800 (15). More pays off on open ground only, in caves the detours wake others.
constexpr int kFoeReach = 9, kWidestBerth = 20;

constexpr int kPortalReach = 10;  // cells: so near the end of a portal the way back through it lies

struct MarchPlan {
    std::vector<game::CellPos> cells;  // vom Nachbarn des Starts bis zur erreichten Zelle
    bool reached = false;              // sonst nur bis zur nächsten erreichbaren Zelle
    game::CellPos end;                 // letzte Zelle des Wegs
    size_t expanded = 0;
    size_t most_sectors = 0;    // loaded at the same time
    uint64_t sector_loads = 0;  // more than the way needs: the limit is too low
};

// Weg von start bis höchstens radius Zellen (Chebyshev) vor goal. avoid: Zellen (y * 6400 + x), die teuer sind,
// weil der Held dort hängen blieb. goal_floor: das Stockwerk des Ziels, -1 für jedes. foes: sleeping enemies, the way
// goes round them, foe_reach cells away, where that is not much longer.
MarchPlan plan_march(const Vfs& vfs, const MarchDoors* doors, const game::CellPos& start, int goal_x, int goal_y,
                     int radius, const std::set<int>& avoid, int goal_floor = -1,
                     const std::vector<game::CellPos>& foes = {}, int foe_reach = kFoeReach);

// Zellen um die Stelle für den Bericht eines Hängers, Boden und Stockwerk 1: '#' nicht begehbar, 'D' geschlossener
// Auslöser, 'o' offener, 5 bis 8 Treppen, 9 Eingang, 0 Ausgang, 'Z' Ziel, 'H' Held.
std::vector<std::string> march_map(game::GameSession& s, int cx, int cy);

}  // namespace sacred::flow
