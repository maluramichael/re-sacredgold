#pragma once
// The second life of the undead (docs/module-combat.md "The undead that rise again"): who stands up once after his
// first death, and how likely a blow is to prevent it.
#include <cstdint>

#include "rules/random.h"
#include "rules/types.h"

namespace sacred::rules {

constexpr int kUndeadClass = 5;  // Creature.pak +0x04

// What counts of the blow that killed.
struct LastBlow {
    Difficulty difficulty = Difficulty::Bronze;
    bool art = false;            // struck with a combat art or an arrow
    int fire = 0, damage = 0;    // the fire damage that got through, and all of it
    bool bonus_undead = false;   // the weapon has a bonus against the undead (nothing sets it yet)
    bool purple_potion = false;  // the killer drank one (nothing sets it yet)
    int set1 = 0, set18 = 0;     // pieces of these sets the hero wears
    float exorcism = 0;          // percent, from effect 863 and the sets 54 and 61
};

// The types that stand up in their own body, once (0x532E5A, 0x532E8D).
bool rises_once(int32_t type);

// Percent against a roll of 0 to 100, after the roll for the fire (0x532BE3 to 0x532D2B).
enum class FireRoll : uint8_t { Missed, Burnt };  // Burnt: the roll fell into the fire's share of the damage
int second_life_chance(const LastBlow& blow, FireRoll fire);

// Rolled for every undead that dies of a blow, in the order of the original. The type it stands up as, 0 for a final
// death. The warrior 32 goes on through 112, 113 or 116 and 114 or 117 to 115 (0x53305B to 0x53338A).
int32_t roll_next_body(Random& r, int32_t type, const LastBlow& blow);

// A half, a third or a quarter of the full health (0x541EBC).
int second_life_health(Random& r, int max_health);

}  // namespace sacred::rules
