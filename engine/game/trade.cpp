#include "game/trade.h"

#include "gamedata/gamedata.h"
#include "rules/balance.h"
#include "rules/item_rules.h"
#include "rules/smith.h"

namespace sacred::game {
namespace {

uint32_t worth(const HeroCharacter& hero, const InventoryItem& item) {
    return rules::trade_worth(rules::Balance(hero.data().balance), item.values, item.category, item.socketed);
}

}  // namespace

const char* trade_result_name(TradeResult r) {
    switch (r) {
        case TradeResult::Ok:
            return "gut";
        case TradeResult::NoRoom:
            return "kein Platz";
        case TradeResult::NoGold:
            return "zu wenig Gold";
        case TradeResult::NotFound:
            return "nicht gefunden";
    }
    return "?";
}

rules::ShopHero shop_hero(const HeroCharacter& hero, rules::Difficulty d) {
    rules::ShopHero h;
    h.hero_class = hero.hero_class();
    h.level = hero.level();
    h.skills = hero.requirements().skills;
    h.difficulty = d;
    return h;
}

InventoryItem shop_inventory_item(const GameData& gd, const rules::ShopItem& item) {
    InventoryItem it = make_inventory_item(gd, item.type, &item.values);
    it.name_key = item.name_key;
    it.socketed = item.socketed;
    return it;
}

uint32_t trade_buy_price(const HeroCharacter& hero, const InventoryItem& item) {
    return rules::buy_price(worth(hero, item), shop_hero(hero, rules::Difficulty::Bronze).skill(rules::kSkillTrading));
}

uint32_t trade_sell_price(const HeroCharacter& hero, const InventoryItem& item) {
    const rules::RequirementInput who = hero.requirements();
    return rules::sell_price(rules::Balance(hero.data().balance), worth(hero, item),
                             shop_hero(hero, rules::Difficulty::Bronze).skill(rules::kSkillTrading),
                             who.attributes[rules::kCharisma], who.level);
}

TradeResult can_buy(const HeroCharacter& hero, const rules::ShopStock& stock, int page, uint32_t id) {
    if (page < 0 || page >= rules::kShopPages) return TradeResult::NotFound;
    const rules::ShopItem* s = stock.page(page).find(id);
    if (!s) return TradeResult::NotFound;
    const InventoryItem it = shop_inventory_item(hero.data(), *s);
    int x = 0, y = 0;
    if (!hero.inventory().backpack().find_free(it.size, x, y)) return TradeResult::NoRoom;
    return hero.inventory().gold() < trade_buy_price(hero, it) ? TradeResult::NoGold : TradeResult::Ok;
}

TradeResult buy(HeroCharacter& hero, rules::ShopStock& stock, int page, uint32_t id) {
    const TradeResult can = can_buy(hero, stock, page, id);
    if (can != TradeResult::Ok) return can;
    rules::ShopItem s;
    stock.remove(page, id, &s);
    InventoryItem it = shop_inventory_item(hero.data(), s);
    const uint32_t price = trade_buy_price(hero, it);
    if (!hero.inventory().add_item(std::move(it))) return TradeResult::NoRoom;
    hero.inventory().spend_gold(price);
    return TradeResult::Ok;
}

TradeResult sell(HeroCharacter& hero, rules::ShopStock& stock, const rules::LootTables& tables, uint32_t id) {
    const InventoryItem* have = hero.inventory().item(id);
    if (!have) return TradeResult::NotFound;
    const uint32_t price = trade_sell_price(hero, *have);
    InventoryItem it;
    if (!hero.inventory().remove(id, &it)) return TradeResult::NotFound;
    hero.inventory().add_gold(price);
    rules::ShopItem s;
    s.type = it.type;
    s.category = it.category;
    s.name_key = it.name_key;
    s.values = it.values;
    s.socketed = std::move(it.socketed);
    const int page = rules::shop_page_of(s.category);
    stock.add(page, std::move(s), tables);
    return TradeResult::Ok;
}

}  // namespace sacred::game
