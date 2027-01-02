#include "game/hero_potions.h"

#include <algorithm>

#include "game/hero_character.h"
#include "gamedata/gamedata.h"
#include "rules/balance.h"
#include "rules/item_rules.h"

namespace sacred::game {

namespace {

constexpr int kHealingKind = 1;

int missing_percent(const HeroCharacter& hero) {
    return std::clamp(100 - hero.health() * 100 / std::max(1, hero.max_health()), 0, 100);
}

}  // namespace

uint32_t potion_to_drink(const HeroCharacter& hero, int belt_kind) {
    const rules::Balance balance(hero.data().balance);
    const HeroInventory& inv = hero.inventory();
    const rules::InventoryGrid& grid = inv.backpack();
    const int missing = missing_percent(hero);
    uint32_t found = 0;
    int heals = 1000;
    for (int y = 0; y < grid.height(); ++y)
        for (int x = 0; x < grid.width(); ++x) {
            const InventoryItem* item = inv.item(grid.at(x, y));
            if (!item || item->category != rules::cat::Potion || rules::belt_kind(item->type) != belt_kind) continue;
            if (belt_kind != kHealingKind) {
                found = item->id;  // the original leaves only the row, so the last row with one decides
                break;
            }
            if (!found) found = item->id;
            const int size = rules::healing_potion_size(item->type);
            const int percent = rules::healing_percent(balance, rules::PotionSize(size), hero.difficulty());
            if (percent > missing && percent < heals) {
                found = item->id;
                heals = percent;
            }
        }
    return found;
}

bool drink_potion(HeroCharacter& hero, uint32_t type) {
    const rules::PotionKind kind = rules::potion_kind(type);
    HeroPotions& p = hero.potions();
    const double seconds = rules::potion_seconds(rules::Balance(hero.data().balance), kind, hero.difficulty());
    switch (kind.effect) {
        case rules::PotionEffect::AgainstUndead:  // a second one only lengthens what is left (0x582D50)
            p.against_undead = std::max(p.against_undead, seconds);
            return true;
        case rules::PotionEffect::Mentor:
            p.mentor = std::max(p.mentor, seconds);
            return true;
        case rules::PotionEffect::Antidote:
            p.poison.drink_antidote(kind.size);
            return true;
        case rules::PotionEffect::Combos:
            // ponytail: every cocktail fills every combo (balance time / PotionDiv is at least 24 times the wait), so
            // no size is looked at.
            hero.refill_combos();
            return true;
        default:
            return false;
    }
}

}  // namespace sacred::game
