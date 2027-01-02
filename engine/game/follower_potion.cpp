#include "game/follower_potion.h"

#include "game/combat.h"
#include "game/hero_character.h"
#include "game/hero_potions.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "rules/balance.h"
#include "rules/item_rules.h"

namespace sacred::game {
namespace {

constexpr double kHurtBelow = 0.99;  // 0x891F60
constexpr int kHealingBelt = 1;

}  // namespace

uint32_t follower_for_potion(GameSession& s) {
    if (!s.has_combat()) return 0;
    uint32_t best = 0;
    int least = 0;
    for (const Creature& c : s.population().creatures()) {
        if (!c.follows() || c.remote) continue;  // the host heals the creatures it runs
        const CreatureFight* f = s.combat().ensure(c.id);
        if (!f || f->health <= 0 || double(f->health) >= kHurtBelow * f->block.max_health) continue;
        if (best && f->block.max_health >= least) continue;
        best = c.id;
        least = f->block.max_health;
    }
    return best;
}

uint32_t heal_follower(GameSession& s) {
    HeroCharacter& hero = s.character();
    const uint32_t follower = hero.fallen() ? 0 : follower_for_potion(s);
    if (!follower) return 0;
    const uint32_t item = potion_to_drink(hero, kHealingBelt);
    if (!item) return 0;
    const uint32_t type = hero.inventory().item(item)->type;
    const int size = rules::healing_potion_size(type);
    if (size < 0) return 0;
    CreatureFight& f = *s.combat().ensure(follower);
    bool used = false;
    f.health = rules::drink_healing(rules::Balance(hero.data().balance), static_cast<rules::PotionSize>(size),
                                    rules::Difficulty::Bronze, f.health, f.block.max_health, &used);
    if (!used) return 0;
    hero.inventory().remove(item);
    return type;
}

}  // namespace sacred::game
