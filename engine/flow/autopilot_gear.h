#pragma once
// How good the hero fights with what he wears, for the autopilot (docs/durchspielen.md "Hilfen"): what a player reads
// off the item tips and the statistics window. An item is tried on in a copy of the hero, so that skills, sets,
// attributes, speed and the hand that a two-handed weapon frees all count.
#include "game/hero_character.h"
#include "rules/shop.h"

namespace sacred::flow {

// Worth of the hero with this item put on, divided by his worth as he is: damage per second times the time he
// survives, both against an opponent with his own present values. Above 1 it is better than what he wears; 0 when he
// may not wear it or it does not fit.
double gear_gain(const game::HeroCharacter& hero, const game::InventoryItem& it);

// The ware that makes him so much stronger that it is worth more than the potions the same gold buys; at is null when
// there is none. reserve: gold that has to be left over.
struct GearOffer {
    int page = -1;
    const rules::GridItem* at = nullptr;
    uint32_t price = 0;
    double gain = 1.0;
};
GearOffer gear_for_sale(const game::HeroCharacter& hero, const rules::ShopStock& stock, uint32_t reserve);

// Twice as strong, a potion lasts twice as long: whether the offer takes him farther than the potions for the same
// gold. funds: his gold and what his healing potions are worth; need: what all the potions he wants cost.
bool beats_potions(const GearOffer& gear, double funds, double need);

// Where a point helps him most by the same measure: the attribute, the place of the skill to raise (-1: none can be
// raised) and the place of the skill to learn in learnable_skills().
int best_attribute(const game::HeroCharacter& hero);
int best_skill(const game::HeroCharacter& hero);
int best_new_skill(const game::HeroCharacter& hero);

}  // namespace sacred::flow
