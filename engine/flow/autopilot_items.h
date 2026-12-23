#pragma once
// What the autopilot makes of items, like a player: which potions heal, what he puts on, which loot he takes along to
// sell and what he buys at the merchant (docs/durchspielen.md). Only reads the state.
#include <cstdint>

#include "game/hero_character.h"
#include "interact/chest_fill.h"
#include "rules/shop.h"

namespace sacred::flow {

// A healing potion that the space key drinks.
bool heals(int category, uint32_t type);
// Healing potions in the backpack.
int healing_potions(const game::HeroInventory& inv);

// The cheapest healing potion in stock that he can afford and carry: page and place; at is null when there is none.
struct ShopSpot {
    int page = -1;
    const rules::GridItem* at = nullptr;
    uint32_t price = 0;
    bool too_dear = false;  // there are potions, but the gold or the backpack does not allow one
};
ShopSpot potion_for_sale(const game::HeroCharacter& hero, const rules::ShopStock& stock);
// A merchant only gets new potions while fewer than 8 stand on the page (0x6DA110). When others take up the shelf, the
// cheapest of them, as long as enough gold stays for the healing potions that come next.
ShopSpot potion_in_the_way(const game::HeroCharacter& hero, const rules::ShopStock& stock);

// Would a player put it on: he may carry it, its place takes it, and with it he is stronger in a fight than with what
// he wears there now (gear_gain in autopilot_gear.h; any kind of weapon for close quarters, no bows; the left hand only
// takes shields).
bool is_upgrade(const game::HeroCharacter& hero, const game::InventoryItem& it);
// Whether what he wears in its place fits into the backpack; otherwise it would stay on the pointer.
bool room_for_worn(const game::HeroCharacter& hero, const game::InventoryItem& it);

// First item in the backpack to sell: goods that are no better than what the hero wears; 0 when none is left. The
// potions that do not heal only go at the end, they would take up the shelf.
enum class Sell { Goods, GoodsAndPotions };
uint32_t goods_to_sell(const game::HeroCharacter& hero, Sell what);
// What a merchant pays for all of them.
uint32_t goods_value(const game::HeroCharacter& hero);
// Loot worth a walk: gold, runes, anything better than what he wears, and goods to sell while the backpack has room.
bool worth_taking(const game::HeroCharacter& hero, const interact::LootItem& item);

}  // namespace sacred::flow
