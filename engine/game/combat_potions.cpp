// The hero's potions over time: their seconds run out, a poison hurts.
#include <algorithm>

#include "game/combat.h"
#include "game/hero_character.h"
#include "game/session.h"

namespace sacred::game {

void Combat::tick_potions(double dt) {
    if (hero_dead()) return;
    HeroPotions& p = s_.character().potions();
    p.against_undead = (std::max)(0.0, p.against_undead - dt);
    p.mentor = (std::max)(0.0, p.mentor - dt);
    if (const int damage = p.poison.tick(dt); damage > 0) hero_drained(damage);
}

}  // namespace sacred::game
