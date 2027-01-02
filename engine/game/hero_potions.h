#pragma once
// What the hero drank and what still works in him (rules/potions.h). Kept in HeroCharacter, ticked by
// Combat::tick_potions, saved in the section "POTN".
#include <cstdint>

#include "rules/potions.h"

namespace sacred::game {

class HeroCharacter;

struct HeroPotions {
    double against_undead = 0, mentor = 0;  // seconds left
    rules::Poisoning poison;

    bool any() const { return against_undead > 0 || mentor > 0 || poison.active(); }
};

// The potion of a belt kind (1 to 5) that a key or a click on the belt takes (0x5DA8C0), 0 without one. Of the healing
// potions the one that heals least and still covers the missing health, else the first.
uint32_t potion_to_drink(const HeroCharacter& hero, int belt_kind);

// Every potion but the healing ones: true when it worked and is used up; the caller removes it.
bool drink_potion(HeroCharacter& hero, uint32_t type);

}  // namespace sacred::game
