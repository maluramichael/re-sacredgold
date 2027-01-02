#pragma once
// What the bosses of the game leave beyond the general bonus (the switch at 0x533E2E by the type of the creature, its
// treasures at 0x5516B0). docs/module-rules.md "The loot of the bosses".
#include <vector>

#include "rules/loot.h"

namespace sacred::rules {

// Changes the number of calls and the bonus of the general loot that follows and puts the items of its own into out.
// Only for a creature with the mark of a boss, after the rolls for champions and bosses.
void roll_boss_loot(const LootTables& t, Random& r, const DropContext& c, int& calls, int& bonus,
                    std::vector<DropItem>& out);

// A treasure: eight piles of gold and up to two items with a key from lo to hi, made up to jitter levels above the
// creature. The chance (per mille) halves after an item and doubles without one, the keys halve for the second.
struct Treasure {
    int chance = 0, lo = 0, hi = 0, jitter = 0;
};
void roll_treasure(const LootTables& t, Random& r, const DropContext& c, Treasure treasure, std::vector<DropItem>& out);

}  // namespace sacred::rules
