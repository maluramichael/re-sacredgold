#pragma once
// Kaufen und Verkaufen (docs/module-rules.md "Händler"): Preise aus engine/rules (buy_price, sell_price,
// 0x43C350) mit der Handelsfertigkeit und dem Charisma des Helden, Gold und Rucksack. Ablauf nach der GOG-Exe
// 2.28 (Seite 0x6DAD90, Kauf 0x6D9840).
#include <cstdint>

#include "game/hero_character.h"
#include "rules/shop.h"

namespace sacred::game {

enum class TradeResult { Ok, NoRoom, NoGold, NotFound };
const char* trade_result_name(TradeResult r);

// Was das Sortiment vom Helden braucht.
rules::ShopHero shop_hero(const HeroCharacter& hero, rules::Difficulty d);

// Der Gegenstand, wie er im Rucksack läge.
InventoryItem shop_inventory_item(const GameData& gd, const rules::ShopItem& item);

uint32_t trade_buy_price(const HeroCharacter& hero, const InventoryItem& item);
uint32_t trade_sell_price(const HeroCharacter& hero, const InventoryItem& item);

// Ginge der Kauf? Erst der Platz im Rucksack, dann das Gold (0x6DAE9A, 0x6DAF71).
TradeResult can_buy(const HeroCharacter& hero, const rules::ShopStock& stock, int page, uint32_t id);
TradeResult buy(HeroCharacter& hero, rules::ShopStock& stock, int page, uint32_t id);
// Verkauft einen Gegenstand aus dem Inventar des Helden (auch am Zeiger): Gold dazu, er kommt auf die Seite
// seiner Kategorie und ist zurückzukaufen; ohne Platz dort verschwindet er.
TradeResult sell(HeroCharacter& hero, rules::ShopStock& stock, const rules::LootTables& tables, uint32_t id);

}  // namespace sacred::game
