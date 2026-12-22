#include "flow/autopilot_items.h"

#include <algorithm>
#include <iterator>

#include "game/trade.h"
#include "gamedata/gamedata.h"
#include "rules/item_rules.h"

namespace sacred::flow {
namespace {

constexpr int kFullShelf = 8;            // with so many potions a merchant gets no new ones
constexpr uint32_t kGoldToSpare = 2500;  // from here on he buys potions that only take up the shelf

// Potions that he neither drinks nor needs for a quest.
bool other_potion(int category, uint32_t type) {
    return category == rules::cat::Potion && rules::belt_kind(type) > 1;
}

// Loot to sell: weapons, armour and jewellery. Runes and everything a quest may want stay.
bool is_goods(int category) {
    namespace cat = rules::cat;
    static const int kGoods[] = {cat::Weapon,  cat::Armour, cat::Ring,   cat::Shield,   cat::Helmet,
                                 cat::Boots,   cat::Belt,   cat::Amulet, cat::Shoulder, cat::Arms,
                                 cat::Greaves, cat::Gloves, cat::Upgrade};
    return std::find(std::begin(kGoods), std::end(kGoods), category) != std::end(kGoods);
}

bool for_sale(const game::HeroCharacter& hero, uint32_t id, const game::InventoryItem& it) {
    return hero.inventory().place_of(id) == game::ItemPlace::Backpack && is_goods(it.category) && !is_upgrade(hero, it);
}

// Wert eines Gegenstands zum Vergleichen mit dem, was er trägt: Schaden, Angriff, Verteidigung und Widerstände.
int item_power(const ItemValues& v) {
    int p = v.attack + v.defense;
    for (int i = 0; i < 4; ++i) p += (v.damage_min[i] + v.damage_max[i]) / 2 + v.resist[i];
    return p;
}

}  // namespace

bool heals(int category, uint32_t type) {
    return category == rules::cat::Potion && rules::belt_kind(type) == 1 && rules::healing_potion_size(type) >= 0;
}

int healing_potions(const game::HeroInventory& inv) {
    return int(std::count_if(inv.items().begin(), inv.items().end(), [&inv](const auto& kv) {
        return heals(kv.second.category, kv.second.type) && inv.place_of(kv.first) == game::ItemPlace::Backpack;
    }));
}

ShopSpot potion_for_sale(const game::HeroCharacter& hero, const rules::ShopStock& stock) {
    ShopSpot best;
    for (int p = 0; p < rules::kShopPages; ++p)
        for (const rules::ShopItem& item : stock.page(p).items) {
            if (rules::healing_potion_size(item.type) < 0) continue;
            if (game::can_buy(hero, stock, p, item.id) != game::TradeResult::Ok) {
                best.too_dear = true;
                continue;
            }
            const uint32_t price = game::trade_buy_price(hero, game::shop_inventory_item(hero.data(), item));
            if (!best.at || price < best.price) {
                best.page = p;
                best.at = stock.page(p).grid.find(item.id);
                best.price = price;
            }
        }
    return best;
}

ShopSpot potion_in_the_way(const game::HeroCharacter& hero, const rules::ShopStock& stock) {
    ShopSpot best;
    if (hero.inventory().gold() < kGoldToSpare) return best;
    for (int p = 0; p < rules::kShopPages; ++p) {
        int potions = 0;
        for (const rules::ShopItem& item : stock.page(p).items) potions += item.category == rules::cat::Potion;
        if (potions < kFullShelf) continue;
        for (const rules::ShopItem& item : stock.page(p).items) {
            if (!other_potion(item.category, item.type) ||
                game::can_buy(hero, stock, p, item.id) != game::TradeResult::Ok)
                continue;
            const uint32_t price = game::trade_buy_price(hero, game::shop_inventory_item(hero.data(), item));
            if (!best.at || price < best.price) best = ShopSpot{p, stock.page(p).grid.find(item.id), price, false};
        }
    }
    return best;
}

bool is_upgrade(const game::HeroCharacter& hero, const game::InventoryItem& it) {
    namespace cat = rules::cat;
    const int c = it.category;
    if (c != cat::Weapon && c != cat::Armour && c != cat::Ring && c != cat::Shield && c != cat::Helmet &&
        c != cat::Boots && c != cat::Belt && c != cat::Amulet && c != cat::Shoulder && c != cat::Arms &&
        c != cat::Greaves && c != cat::Gloves)
        return false;
    const game::HeroInventory& inv = hero.inventory();
    if (game::HeroInventory::may_use(it, hero.requirements()) != game::InventoryResult::Ok) return false;
    const int slot = inv.slot_for(it);
    if (slot < 0) return false;
    const uint32_t worn = inv.equipped(slot);
    const game::InventoryItem* now = worn ? inv.item(worn) : nullptr;
    if (c == cat::Weapon) {
        if (slot != rules::kRightHand || it.weapon_kind == 7 || it.weapon_kind == 12 || it.weapon_kind == 14)
            return false;
        if (now && now->weapon_kind != it.weapon_kind) return false;
    }
    if (slot == rules::kLeftHand && c != cat::Shield) return false;
    return item_power(it.values) > (now ? item_power(now->values) : 0);
}

bool room_for_worn(const game::HeroCharacter& hero, const game::InventoryItem& it) {
    const game::HeroInventory& inv = hero.inventory();
    const int slot = inv.slot_for(it);
    const game::InventoryItem* worn = slot < 0 ? nullptr : inv.item(inv.equipped(slot));
    int x = 0, y = 0;
    return !worn || inv.backpack().find_free(worn->size, x, y);
}

uint32_t goods_to_sell(const game::HeroCharacter& hero, Sell what) {
    for (const auto& kv : hero.inventory().items()) {
        const bool potion = what == Sell::GoodsAndPotions && other_potion(kv.second.category, kv.second.type) &&
                            hero.inventory().place_of(kv.first) == game::ItemPlace::Backpack;
        if (potion || for_sale(hero, kv.first, kv.second)) return kv.first;
    }
    return 0;
}

uint32_t goods_value(const game::HeroCharacter& hero) {
    uint32_t sum = 0;
    for (const auto& kv : hero.inventory().items())
        if (for_sale(hero, kv.first, kv.second)) sum += game::trade_sell_price(hero, kv.second);
    return sum;
}

bool worth_taking(const game::HeroCharacter& hero, const interact::LootItem& item) {
    if (item.gold > 0 || item.category == rules::cat::Rune) return true;
    const game::InventoryItem it = game::make_inventory_item(hero.data(), item.type, &item.values);
    int x = 0, y = 0;
    return is_upgrade(hero, it) || (is_goods(it.category) && hero.inventory().backpack().find_free(it.size, x, y));
}

}  // namespace sacred::flow
