#pragma once
// What the bosses of the game leave beyond the general bonus (the switch at 0x533E2E by the type of the creature, its
// treasures at 0x5516B0). docs/module-rules.md "The loot of the bosses".
#include <vector>

#include "rules/loot.h"

namespace sacred::rules {

// The number of calls and the bonus of the general loot that follows, and the boss's own items.
struct BossChange {
    int calls = 0, bonus = 0;
    std::vector<DropItem> out;
};
// Only for a creature with the mark of a boss, after the rolls for champions and bosses.
void roll_boss_loot(const LootTables& t, Random& r, const DropContext& c, BossChange& change);

}  // namespace sacred::rules
