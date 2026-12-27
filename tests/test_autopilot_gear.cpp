// What the autopilot wears, buys to wear and spends its points on (engine/flow/autopilot_gear.h, SAC-5820).
#include <string>

#include "assets/vfs.h"
#include "check.h"
#include "flow/autopilot_gear.h"
#include "flow/autopilot_items.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "game/trade.h"
#include "gamedata/gamedata.h"
#include "rules/character.h"
#include "rules/item_rules.h"

using namespace sacred;
using sacred::test::check;

namespace {

// The weapon in the hero's right hand, nullptr without.
const game::InventoryItem* worn_weapon(const game::HeroCharacter& hero) {
    const game::HeroInventory& inv = hero.inventory();
    for (const auto& kv : inv.items())
        if (kv.second.category == rules::cat::Weapon && inv.place_of(kv.first) == game::ItemPlace::Equipped)
            return &kv.second;
    return nullptr;
}

// The same weapon as a new item with its damage multiplied.
game::InventoryItem forged(const game::InventoryItem& from, double damage) {
    game::InventoryItem it = from;
    it.id = 0;
    for (int k = 0; k < rules::kDamageKinds; ++k) {
        it.values.damage_min[k] = uint16_t(from.values.damage_min[k] * damage);
        it.values.damage_max[k] = uint16_t(from.values.damage_max[k] * damage);
    }
    return it;
}

game::SessionConfig seraphim() {
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    return cfg;
}

}  // namespace

SACRED_TEST_DATA(autopilot_gear_gain) {
    const Vfs vfs(game_dir, "");
    game::GameSession s(vfs, seraphim());
    s.load_all();
    const game::HeroCharacter& hero = s.character();
    const game::InventoryItem* worn = worn_weapon(hero);
    check(worn != nullptr, "the hero starts with a weapon");
    if (!worn) return;
    const game::InventoryItem better = forged(*worn, 3.0), worse = forged(*worn, 0.5);
    check(flow::gear_gain(hero, better) > 1.1 && flow::is_upgrade(hero, better), "three times the damage is better");
    check(flow::gear_gain(hero, worse) < 1.0 && !flow::is_upgrade(hero, worse), "half the damage is not");
    check(!flow::is_upgrade(hero, forged(*worn, 1.0)), "the same weapon again is not");
    game::InventoryItem bow = better;
    bow.weapon_kind = 7;
    check(flow::gear_gain(hero, bow) == 0, "no bows");
    check(worn_weapon(hero) == worn && !hero.inventory().held(), "trying on leaves the hero as he is");
}

SACRED_TEST_DATA(autopilot_buys_gear) {
    const Vfs vfs(game_dir, "");
    game::GameSession s(vfs, seraphim());
    s.load_all();
    game::HeroCharacter& hero = s.character();
    const game::InventoryItem* worn = worn_weapon(hero);
    if (!worn) return check(false, "the hero starts with a weapon");
    rules::ShopStock stock;
    game::HeroInventory& inv = hero.inventory();
    const uint32_t sold = inv.add_item(forged(*worn, 3.0));
    const rules::LootTables tables(hero.data());
    check(sold && game::sell(hero, stock, tables, sold) == game::TradeResult::Ok, "a good weapon lies in the shop");
    inv.set_gold(1000000);
    const flow::GearOffer offer = flow::gear_for_sale(hero, stock, 0);
    check(offer.at && offer.gain > 1.1 && offer.price > 0, "with gold he wants it");
    check(!flow::gear_for_sale(hero, stock, 1000000).at, "not with the gold for the potions");
    inv.set_gold(offer.price ? offer.price - 1 : 0);
    check(!flow::gear_for_sale(hero, stock, 0).at, "not when it is too dear");
    inv.set_gold(1000000);
    inv.add_item(forged(*worn, 3.0));
    check(!flow::gear_for_sale(hero, stock, 0).at, "not when as good a one waits in the backpack");
}

SACRED_TEST(autopilot_gear_against_potions) {
    flow::GearOffer gear;
    gear.price = 6000, gear.gain = 1.3;
    check(flow::beats_potions(gear, 60000, 80000), "a tenth of the gold for a third more strength");
    check(!flow::beats_potions(gear, 20000, 80000), "a third of the gold is too much for it");
    check(flow::beats_potions(gear, 90000, 80000), "gold beyond the potions he needs is free");
    check(!flow::beats_potions(gear, 5000, 80000), "not without the gold");
}

SACRED_TEST(autopilot_drinks_by_the_hardest_blow) {
    const int calm = flow::drink_below(1000, 0);
    check(calm > 150 && calm < 300, "small blows: late, a potion heals fully");
    check(flow::drink_below(1000, 100) == calm, "a small blow changes nothing");
    check(flow::drink_below(1000, 316) > 316, "a dragon's blow would kill him: earlier");
    check(flow::drink_below(1000, 5000) <= 600, "never while he is nearly well");
}

SACRED_TEST_DATA(autopilot_spends_points) {
    const Vfs vfs(game_dir, "");
    game::GameSession s(vfs, seraphim());
    s.load_all();
    game::HeroCharacter hero = s.character();
    check(flow::best_skill(hero) < 0, "nothing to raise without points");
    hero.add_experience(rules::experience_for_level(5));
    const int skill = flow::best_skill(hero), attribute = flow::best_attribute(hero);
    check(skill >= 0 && hero.can_raise_skill(skill), "a skill that can be raised");
    const int id = skill >= 0 ? hero.sheet().skills[size_t(skill)].id : 0;
    check(id != 14, "not magic lore for one who strikes, but " + std::to_string(id));
    check(attribute >= 0 && attribute < rules::kAttributes && hero.spend_attribute(attribute), "an attribute");
    const int learn = flow::best_new_skill(hero);
    check(!hero.learnable_skills().empty() && learn >= 0 && learn < int(hero.learnable_skills().size()),
          "one of the skills on offer");
}

// Runes of another class fill the backpack and nobody else reads them: he sells them and leaves new ones lying. Runes
// he can read and those without an art (portals, quests) stay (SAC-6294).
SACRED_TEST_DATA(autopilot_sells_foreign_runes) {
    const Vfs vfs(game_dir, "");
    game::GameSession s(vfs, seraphim());
    s.load_all();
    game::HeroCharacter& hero = s.character();
    game::HeroInventory& inv = hero.inventory();
    while (const uint32_t id = flow::goods_to_sell(hero, flow::Sell::Goods)) inv.remove(id);
    int foreign = 0, own = 0, kept = 0;
    const ItemTable& items = hero.data().items;
    for (uint32_t type = 0; type < items.size(); ++type) {
        const game::InventoryItem it = game::make_inventory_item(hero.data(), type);
        if (it.category != rules::cat::Rune) continue;
        const bool readable =
            game::HeroInventory::may_use(it, hero.requirements()) != game::InventoryResult::WrongClass;
        const uint32_t id = inv.add_item(it);
        if (!id) continue;
        const bool sells = flow::goods_to_sell(hero, flow::Sell::Goods) == id;
        if (items[type].rune() == 0) {
            kept += !sells;
            check(!sells, "a rune without an art stays: " + std::to_string(type));
        } else {
            check(sells == !readable, "rune " + std::to_string(type));
            ++(readable ? own : foreign);
        }
        inv.remove(id);
    }
    check(foreign > 0 && own > 0, std::to_string(foreign) + " foreign runes, " + std::to_string(own) + " own, " +
                                      std::to_string(kept) + " without an art");
}

// Loot for the price of dozens of potions stayed lying: the free cells of the backpack were in pieces, and cheap goods
// took the room of dear ones (SAC-6294).
SACRED_TEST_DATA(autopilot_makes_room_for_loot) {
    const Vfs vfs(game_dir, "");
    game::GameSession s(vfs, seraphim());
    s.load_all();
    game::HeroCharacter& hero = s.character();
    hero.add_experience(rules::experience_for_level(20));  // the level caps what a merchant pays
    game::HeroInventory& inv = hero.inventory();
    const std::vector<rules::GridItem> start = inv.backpack().items();
    for (const rules::GridItem& g : start) inv.remove(g.object_id);
    constexpr uint32_t kPotion = 5171;
    const int width = inv.backpack().width(), height = inv.backpack().height();
    for (int y = 0; y < height; ++y)
        for (int x = y % 2; x < width; x += 2) inv.add_item_at(game::make_inventory_item(hero.data(), kPotion), x, y);
    check(inv.backpack().free_cells() == width * height / 2, "every other cell holds a potion");

    // Two shields he cannot wear, one of them worth a lot.
    interact::LootItem cheap;
    for (uint32_t type = 1; type < hero.data().items.size() && !cheap.type; ++type) {
        const game::InventoryItem it = game::make_inventory_item(hero.data(), type);
        if (it.category == rules::cat::Shield && it.size.width > 1) cheap.type = type, cheap.values = it.values;
    }
    cheap.values.required_level = 200;
    interact::LootItem dear = cheap;
    dear.values.defense = 2000;
    check(!flow::worth_taking(hero, cheap) && flow::wants_sorting(hero, cheap), "room enough, but in pieces");
    check(inv.sort_backpack(true), "sorting single cells works");
    check(flow::worth_taking(hero, cheap) && !flow::wants_sorting(hero, cheap), "sorted it fits");
    while (inv.backpack().free_cells() > 40) inv.add_item(game::make_inventory_item(hero.data(), kPotion));
    check(!flow::worth_taking(hero, cheap), "with little room not the cheap one");
    check(flow::worth_taking(hero, dear), "but the dear one");
}
