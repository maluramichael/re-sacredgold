#pragma once
// The damages of the statistics window (Hud::draw_stats, docs/module-hud.md "Statistics window: To Hit and Combat
// Arts"): the lines "Weapon" (0x6AB5A0) and "Combat Arts" (0x6A6550, drawn at 0x6AB84B).
#include "rules/types.h"

namespace sacred::game {

class HeroCharacter;
class HeroInventory;

struct ShownDamage {
    rules::PerKind least{}, most{};
    int total_least = 0, total_most = 0;
};

// Two weapons, or one of weapon class 8: each hit deals half the damage.
bool two_weapons_held(const HeroInventory& inv);

ShownDamage shown_weapon_damage(const HeroCharacter& hero);
// Of the art in the selected slot at its level with the items' bonus. "0-0" without an art, "2-2" for an art without
// damage: the original adds 0.5 to each kind of a weapon art and to the sum.
ShownDamage shown_art_damage(const HeroCharacter& hero);

}  // namespace sacred::game
