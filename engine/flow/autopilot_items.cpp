#include "flow/autopilot_items.h"

#include <algorithm>
#include <iterator>

#include "flow/autopilot_gear.h"
#include "game/trade.h"
#include "gamedata/gamedata.h"
#include "rules/item_rules.h"

namespace sacred::flow {
namespace {

constexpr int kAmpleRoom = 60, kGoldPerCell = 250;  // loot: from so many free cells on he takes all of it
constexpr int kDrinkBelow = 22;                     // percent of his health ...
constexpr int kDrinkMost = 60;                      // ... and never above this, however hard the blows are
constexpr double kUpgrade = 1.02;                   // so much better a find has to be, else he keeps swapping
constexpr int kFullShelf = 8;                       // with so many potions a merchant gets no new ones
constexpr uint32_t kGoldToSpare = 2500;             // from here on he buys potions that only take up the shelf

// Potions that he neither drinks nor needs for a quest.
bool other_potion(int category, uint32_t type) {
    return category == rules::cat::Potion && rules::belt_kind(type) > 1;
}

// Loot to sell: weapons, armour and jewellery. Everything a quest may want stays.
bool is_goods(int category) {
    namespace cat = rules::cat;
    static constexpr int kGoods[] = {cat::Weapon,  cat::Armour, cat::Ring,   cat::Shield,   cat::Helmet,
                                     cat::Boots,   cat::Belt,   cat::Amulet, cat::Shoulder, cat::Arms,
                                     cat::Greaves, cat::Gloves, cat::Upgrade};
    return std::find(std::begin(kGoods), std::end(kGoods), category) != std::end(kGoods);
}

// The rune of an art that only another class learns. Runes without an art (portals, quests) are none of these.
bool foreign_rune(const game::HeroCharacter& hero, const game::InventoryItem& it) {
    if (it.category != rules::cat::Rune) return false;
    const ItemTable& items = hero.data().items;
    return it.type < items.size() && items[it.type].rune() != 0 &&
           game::HeroInventory::may_use(it, hero.requirements()) == game::InventoryResult::WrongClass;
}

bool for_sale(const game::HeroCharacter& hero, uint32_t id, const game::InventoryItem& it) {
    if (hero.inventory().place_of(id) != game::ItemPlace::Backpack) return false;
    return foreign_rune(hero, it) || (is_goods(it.category) && !is_upgrade(hero, it));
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

namespace {

int potions_on(const rules::ShopPage& page) {
    return int(std::count_if(page.items.begin(), page.items.end(),
                             [](const rules::ShopItem& item) { return item.category == rules::cat::Potion; }));
}

}  // namespace

bool room_for_other_potion(const rules::ShopStock& stock) {
    for (int p = 0; p < rules::kShopPages; ++p)
        if (potions_on(stock.page(p)) + 1 >= kFullShelf) return false;
    return true;
}

ShopSpot potion_in_the_way(const game::HeroCharacter& hero, const rules::ShopStock& stock) {
    ShopSpot best;
    if (hero.inventory().gold() < kGoldToSpare) return best;
    for (int p = 0; p < rules::kShopPages; ++p) {
        if (potions_on(stock.page(p)) < kFullShelf) continue;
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
    if (game::HeroInventory::may_use(it, hero.requirements()) != game::InventoryResult::Ok) return false;
    // The left hand is for a shield: a torch there would keep him from every weapon for two hands.
    if (hero.inventory().slot_for(it) == rules::kLeftHand && c != cat::Shield) return false;
    return gear_gain(hero, it) > kUpgrade;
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
        if (for_sale(hero, kv.first, kv.second)) return kv.first;
    }
    return what == Sell::GoodsAndPotions ? other_potion_carried(hero.inventory()) : 0;
}

uint32_t other_potion_carried(const game::HeroInventory& inv) {
    for (const auto& kv : inv.items())
        if (other_potion(kv.second.category, kv.second.type) && inv.place_of(kv.first) == game::ItemPlace::Backpack)
            return kv.first;
    return 0;
}

uint32_t goods_value(const game::HeroCharacter& hero) {
    uint32_t sum = 0;
    for (const auto& kv : hero.inventory().items())
        if (for_sale(hero, kv.first, kv.second)) sum += game::trade_sell_price(hero, kv.second);
    return sum;
}

int drink_below(int max_health, int hardest_blow) {
    return (std::max)(max_health * kDrinkBelow / 100,
                      (std::min)(hardest_blow * 14 / 10, max_health * kDrinkMost / 100));
}

namespace {
// Goods, and with little room left only those that bring enough gold for the cells they take.
bool pays_its_room(const game::HeroCharacter& hero, const game::InventoryItem& it) {
    if (!is_goods(it.category)) return false;
    return hero.inventory().backpack().free_cells() >= kAmpleRoom ||
           int(game::trade_sell_price(hero, it)) >= kGoldPerCell * it.size.width * it.size.height;
}
}  // namespace

bool worth_taking(const game::HeroCharacter& hero, const interact::LootItem& item) {
    if (item.gold > 0) return true;
    const game::InventoryItem it = game::make_inventory_item(hero.data(), item.type, &item.values);
    if (hero.inventory().backpack().free_cells() - it.size.width * it.size.height < kSpareRoom) return false;
    if (heals(it.category, it.type)) return true;
    if (it.category == rules::cat::Rune) return !foreign_rune(hero, it);
    int x = 0, y = 0;
    return is_upgrade(hero, it) || (pays_its_room(hero, it) && hero.inventory().backpack().find_free(it.size, x, y));
}

bool wants_sorting(const game::HeroCharacter& hero, const interact::LootItem& item) {
    if (item.gold > 0) return false;
    const game::InventoryItem it = game::make_inventory_item(hero.data(), item.type, &item.values);
    int x = 0, y = 0;
    return hero.inventory().backpack().free_cells() - it.size.width * it.size.height >= kSpareRoom &&
           pays_its_room(hero, it) && !hero.inventory().backpack().find_free(it.size, x, y);
}

}  // namespace sacred::flow
