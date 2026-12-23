// What the hero shouts as an art starts: the art's own cry (0x6828E0) and the class's battle cry (0x6835F4,
// 0x682ACB), ids of sound.pak by the names of the exe's table. docs/combat/kampfkuenste.md "Battle cries".
#include "game/arts.h"
#include "game/combat.h"
#include "game/game.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "rules/types.h"

namespace sacred::game {
namespace {

constexpr uint16_t kJumpInPulk = 2098, kNeckbreaker = 2099, kAura = 2101, kHandOfGod = 2102, kWeaponThrow = 2103;

// BATTLECRY_01..10 of the class, line 0..9; the Mage's ids come in three runs.
uint16_t battle_cry(int type, int line) {
    switch (type) {
        case rules::kSeraphim:
            return uint16_t(16500 + line);
        case rules::kGladiator:
            return uint16_t(16390 + line);
        case rules::kMage:
            return uint16_t(line < 4 ? 16466 + line : line < 8 ? 16492 + line : 16528 + line);
        case rules::kDarkElf:
            return uint16_t(16350 + line);
        case rules::kWoodElf:
            return uint16_t(16430 + line);
        case rules::kVampiressDay:
            return uint16_t(16540 + line);
        case rules::kVampiressNight:
            return uint16_t(20300 + line);  // REALVAMP
        case rules::kDwarf:
            return uint16_t(21578 + line);
        case rules::kDaemon:
            return uint16_t(21546 + line);
        default:
            return 0;
    }
}

}  // namespace

// at_order: the art starts where the order found the hero. After a walk or a step back the exe posts the event with
// the id 0 (0x4FD87A, 0x4FDE34): the art's own cry plays, the battle cry finds no hero and stays silent.
void HeroArts::cry(bool at_order) {
    const int id = action_.id;
    const Hero& h = s_.game().hero();
    const bool coin = cry_dice_() % 2 == 0;
    uint16_t own = 0;
    bool sure = false;
    if (id == 1003) {
        own = kJumpInPulk;
        sure = true;
    } else if (id >= 1009 && id <= 1011) {
        own = uint16_t(kNeckbreaker + (coin ? 0 : 1));
        sure = true;
    } else if (id == 1012) {
        own = at_order ? kHandOfGod : kAura;
    } else if (id == 1013) {
        own = uint16_t(kWeaponThrow + (coin ? 0 : 1));
        sure = true;
    } else if (id >= 1014 && id <= 1016) {
        own = kAura;
    }
    sound(own, h.x, h.y, h.floor);
    if (!at_order || id == 1012) return;
    const int type = night_form() ? int(rules::kVampiressNight) : hero().hero_class();
    // One in two for the Gladiator and the Vampiress, one in three for the others.
    const bool often = type == rules::kGladiator || type == rules::kVampiressDay || type == rules::kVampiressNight;
    const int line = int(cry_dice_() % 10);
    if (!sure && cry_dice_() % (often ? 2 : 3) != 0) return;
    const uint16_t shout = battle_cry(type, line);
    if (!shout) return;
    c_.emit(CombatEvent::Kind::Cry, 0, 0, id, h.x, h.y, h.floor);
    c_.events_.back().sound = shout;
}

}  // namespace sacred::game
