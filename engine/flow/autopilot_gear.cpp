#include "flow/autopilot_gear.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

#include "flow/autopilot_items.h"
#include "game/trade.h"
#include "gamedata/gamedata.h"
#include "rules/combat.h"
#include "rules/item_rules.h"

namespace sacred::flow {
namespace {

constexpr double kWorthBuying = 1.15;  // so much stronger a ware has to make him

// Damage per second of a against b, without the hit's rolls.
double damage_rate(const rules::CombatBlock& a, const rules::CombatBlock& b) {
    double sum = 0;
    for (size_t k = 0; k < a.damage_min.size(); ++k)
        sum += rules::damage_after_resistance((a.damage_min[k] + a.damage_max[k]) / 2.0f, b.resistance[k]);
    return sum * rules::hit_chance(a.attack, b.defense) * a.attack_speed;
}

bool shoots(int weapon_kind) {
    return weapon_kind == 7 || weapon_kind == 12 || weapon_kind == 13 || weapon_kind == 14;
}

// The worth of `then` over that of `now`, both against an opponent with the values of `now`: damage per second times
// the time to live.
double gain(const rules::CombatBlock& then, const rules::CombatBlock& now) {
    return damage_rate(then, now) / (std::max)(1e-6, damage_rate(now, then)) * then.max_health /
           (std::max)(1, now.max_health);
}

// Raises the skill in this place as far as the level of the hero allows, with points that he will get in time.
void practise(game::HeroCharacter& hero, int slot) {
    hero.add_points(0, hero.level());
    while (hero.can_raise_skill(slot) && hero.raise_skill(slot)) {
    }
}

}  // namespace

int best_attribute(const game::HeroCharacter& hero) {
    int best = rules::kStrength;
    double most = 0;
    for (int a = 0; a < rules::kAttributes; ++a) {
        game::HeroCharacter trial(hero);
        trial.add_points(5, 0);
        for (int i = 0; i < 5; ++i) trial.spend_attribute(a);
        const double g = gain(trial.block(), hero.block());
        if (g > most) most = g, best = a;
    }
    return best;
}

int best_skill(const game::HeroCharacter& hero) {
    int best = -1;
    double most = 0;
    for (int i = 0; i < int(hero.sheet().skills.size()); ++i) {
        if (!hero.can_raise_skill(i)) continue;
        game::HeroCharacter trial(hero);
        trial.raise_skill(i);
        const double g = gain(trial.block(), hero.block());
        if (g > most) most = g, best = i;
    }
    return best;
}

int best_new_skill(const game::HeroCharacter& hero) {
    const std::vector<int> open = hero.learnable_skills();
    int best = 0;
    double most = 0;
    for (int i = 0; i < int(open.size()); ++i) {
        game::HeroCharacter trial(hero);
        if (!trial.learn_skill(open[size_t(i)])) continue;
        practise(trial, int(trial.sheet().skills.size()) - 1);
        const double g = gain(trial.block(), hero.block());
        if (g > most) most = g, best = i;
    }
    return best;
}

double gear_gain(const game::HeroCharacter& hero, const game::InventoryItem& it) {
    if (it.category == rules::cat::Weapon && shoots(it.weapon_kind)) return 0;  // he fights at close quarters
    game::HeroCharacter trial(hero);
    game::HeroInventory& inv = trial.inventory();
    const int slot = inv.slot_for(it);
    if (slot < 0 || inv.held()) return 0;
    const rules::RequirementInput who = trial.requirements();
    if (!inv.hold_item(it) || inv.equip_held(slot, who) != game::InventoryResult::Ok) return 0;
    trial.refresh();
    return gain(trial.block(), hero.block());
}

GearOffer gear_for_sale(const game::HeroCharacter& hero, const rules::ShopStock& stock, uint32_t reserve) {
    GearOffer best;
    double best_rate = 0;
    const game::HeroInventory& inv = hero.inventory();
    const uint32_t gold = inv.gold();
    std::set<int> waiting;  // places for which something better already lies in the backpack
    for (const auto& kv : inv.items())
        if (inv.place_of(kv.first) == game::ItemPlace::Backpack && is_upgrade(hero, kv.second))
            waiting.insert(inv.slot_for(kv.second));
    for (int p = 0; p < rules::kShopPages; ++p)
        for (const rules::ShopItem& ware : stock.page(p).items) {
            if (game::can_buy(hero, stock, p, ware.id) != game::TradeResult::Ok) continue;
            const game::InventoryItem it = game::shop_inventory_item(hero.data(), ware);
            const uint32_t price = game::trade_buy_price(hero, it);
            if (price + reserve > gold || !is_upgrade(hero, it) || waiting.count(inv.slot_for(it))) continue;
            const double gain = gear_gain(hero, it);
            const double rate = std::log((std::max)(1.0, gain)) / (std::max)(1u, price);
            if (gain < kWorthBuying || rate <= best_rate) continue;
            best_rate = rate;
            best = GearOffer{p, stock.page(p).grid.find(ware.id), price, gain};
        }
    return best;
}

bool beats_potions(const GearOffer& gear, double funds, double need) {
    return (std::min)(need, funds - gear.price) * gear.gain > (std::min)(need, funds);
}

}  // namespace sacred::flow
