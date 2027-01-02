#pragma once
// Creatures of the fills that outlive the hero's visit (docs/module-flow.md "Kept creatures"). Leaving a sector puts
// the living ones on its list and holds the sector (0x4954C0), entering it puts them back (0x4939F0). FillSector makes
// nothing in a held sector as long as the last fill was in the same area (0x47CD02); a fill in another area drops the
// lists of all sectors outside that area (0x47CD5A).
#include <map>
#include <vector>

#include "game/actors.h"

namespace sacred::game {

class Combat;
class SaveReader;
class SaveWriter;

struct KeptCreature {
    Creature body;        // only what the original's record of 48 bytes has: see leave()
    int fight_level = 0;  // 0: it never was in a fight, its values are still to be rolled
    bool champion = false;
    int health = 0;
};

struct SectorInArea {
    int sector = 0;  // y * 100 + x
    int area = 0;
};

class KeptCreatures {
public:
    struct Sector {
        bool held = false;  // the original's time of leaving (+0x59C), which it only compares with 0
        int area = 0;
        std::vector<KeptCreature> creatures;
    };
    struct State {
        int last_area = -1;             // of the last fill (0x94E080)
        std::map<int, Sector> sectors;  // y * 100 + x
    };

    // In a network game nothing is kept and every entering fills anew (0x182EBEC).
    void set_network(bool on) { network_ = on; }
    // The original keeps no health: its survivors come back unhurt. Ours keep their wounds unless this is set.
    void set_heals(bool on) { heals_ = on; }

    // The hero leaves the sector, before its creatures are removed.
    void leave(SectorInArea from, const Population& pop, ActorTypes& types, const Combat& combat);
    // He is back and the Enter function has run.
    void come_back(int sector, Population& pop, Combat& combat);
    // A fill is about to run in the sector; false: it makes nothing.
    bool begin_fill(SectorInArea at);

    const State& state() const { return state_; }
    void restore(State s) { state_ = std::move(s); }
    static void write(SaveWriter& w, const State& s);
    static State read(SaveReader& r);  // throws on broken data

private:
    State state_;
    bool network_ = false;
    bool heals_ = false;
};

}  // namespace sacred::game
