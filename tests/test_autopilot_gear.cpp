// What the autopilot wears, buys to wear and spends its points on (engine/flow/autopilot_gear.h, SAC-5820).
#include <string>

#include "assets/vfs.h"
#include "check.h"
#include "flow/autopilot_gear.h"
#include "flow/autopilot_items.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "game/trade.h"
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
