#include "game/animal_foes.h"

#include "game/actors.h"
#include "game/arts.h"
#include "game/combat.h"
#include "game/session.h"

namespace sacred::game {
namespace {

constexpr int kAnimalClass = 6;  // Creature.pak +0x04 (0x426A30)

bool can_turn(const GameSession& s, ActorTypes& types, const Creature& c) {
    return !c.hostile && !c.gone && !c.dead && !c.remote && !c.follows() &&
           types.get(c.type).creature_class == kAnimalClass && !(s.has_combat() && s.combat().arts().is_summoned(c.id));
}

}  // namespace

void update_animal_foes(GameSession& s, bool wanted) {
    for (Creature& c : s.population().creatures()) {
        if (wanted && can_turn(s, s.types(), c)) {
            c.hostile = c.foe_by_item = true;
        } else if (c.foe_by_item && (!wanted || c.follows())) {
            c.hostile = c.foe_by_item = false;
            if (s.has_combat()) s.combat().script_break_off(c.id);
        }
    }
}

}  // namespace sacred::game
