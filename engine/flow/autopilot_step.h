#pragma once
// What the autopilot remembers while one step of a route runs (flow/autopilot.h).
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <vector>

#include "game/coords.h"

namespace sacred::flow {

// "gate": near a cave entrance every click sends the hero to one stored cell (treppe.bin). When he already stands on it
// and a script lays the trigger area only then, no click moves him and the area never fires. So he goes back the way
// he came and walks in again (SAC-6297).
class GateRetreat {
public:
    // At every look of the step: true while he has to walk back towards start().
    bool walks_back(const game::CellPos& hero);
    const game::CellPos& start() const { return start_; }
    void landed() { *this = GateRetreat(); }  // a teleport: the way he came is gone

private:
    game::CellPos start_{-1, -1, 0}, stood_{-1, -1, 0};
    int looks_ = 0;  // in a row on the cell stood_, or on the way back
    bool back_ = false;
};

struct StepState {  // Zustand des laufenden Schritts, bei jedem neuen Schritt geleert
    int phase = 0;
    int quiet = 0;  // Bilder ohne etwas zu tun
    int tries = 0;
    uint32_t serial = 0, item = 0, target = 0;
    uint64_t since = 0;  // "wait": the frame it began
    int sold = 0;        // "buy": items sold before buying
    int menus = 0;       // how often the game menu was in the way
    // "buy": visits that ended with a sold out shop, clicks on the merchant, the visit he walks up blindly for
    int visits = 0, spoken = 0, blind_visit = -1;
    int had = 0;                           // "buy": healing potions before the last purchase
    bool closing = false, sorted = false;  // "buy": nothing more to buy, sells the other potions; sorted up
    double last_x = 0, last_y = 0;
    int stuck = 0;
    double far_x = 0, far_y = 0;  // Platz vor acht Klicks: wer hin und her läuft, kommt nicht voran
    int far_n = 0, wander = 0;
    bool jumped = false;         // "gate": between two looks he was suddenly far away, that is the teleport ...
    int jump_x = 0, jump_y = 0;  // ... and the cell he left
    int seen_x = 0, seen_y = 0;  // "gate": where he stood when the step last ran
    bool onto = false;           // "gate": he has to step onto the cell itself
    int onto_tries = 0;
    GateRetreat retreat;
    uint64_t walked = 0;  // Bild des letzten Klicks zum Laufen
    std::map<uint32_t, int> attempts;
    double held_x = 0, held_y = 0;  // "hunt": where he stood at the last look at an approach
    int held = 0;                   // and the looks in a row without a step
    int approaches = 0;             // "hunt": approaches he broke off because he only ran to and fro
    // "hunt": the last try at the named one, from the cells beside him
    bool from_sides = false;
    int side = 0, side_clicks = 0, side_health = 0;
    uint64_t side_since = 0;
    std::set<uint32_t> refused;
    // "march": der geplante Weg, wie weit er darauf ist, sein Ziel und die Stellen, an denen er hing.
    std::vector<game::CellPos> way;
    size_t along = 0;
    int goal_x = 0, goal_y = 0, goal_floor = -1;
    std::set<int> avoid;
    std::set<int> sectors;  // "march" while wary: those he planned in
};

}  // namespace sacred::flow
