// Drinking: the belt, the key and a right click in the backpack.
#include "game/hero_character.h"
#include "game/hero_potions.h"
#include "gamedata/gamedata.h"
#include "hud/hud.h"
#include "rules/balance.h"
#include "rules/item_rules.h"

namespace sacred::hud {

void Hud::drink(game::HeroCharacter& hero, int kind, HudFrame& out) {
    const uint32_t id = game::potion_to_drink(hero, kind + 1);
    if (id)
        drink_item(hero, id, out);
    else
        out.message = "kein Trank dieser Art";
}

void Hud::drink_item(game::HeroCharacter& hero, uint32_t id, HudFrame& out) {
    game::HeroInventory& inv = hero.inventory();
    const uint32_t type = inv.item(id)->type;
    const int size = rules::healing_potion_size(type);
    if (size >= 0) {
        bool used = false;
        const int h = rules::drink_healing(rules::Balance(hero.data().balance), static_cast<rules::PotionSize>(size),
                                           rules::Difficulty::Bronze, hero.health(), hero.max_health(), &used);
        if (!used) {
            out.message = "Leben schon voll";
            return;
        }
        hero.set_health(h);
        out.message = "Heiltrank getrunken: Leben " + std::to_string(h);
    } else if (game::drink_potion(hero, type)) {
        out.message = "potion " + std::to_string(type) + " drunk";
    } else {
        out.message = "potion " + std::to_string(type) + " has no effect";
        return;
    }
    inv.remove(id);
    out.sounds.push_back(kSoundDrink[id % 3]);  // das Original würfelt rand() % 3
    out.sounds.push_back(kSoundUseItem);
}

}  // namespace sacred::hud
