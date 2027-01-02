#include "rules/second_life.h"

#include <algorithm>

namespace sacred::rules {

namespace {

int32_t next_body(Random& r, int32_t type) {
    switch (type) {
        case 32:
            if (r.roll(0, 2) == 0) return 113;
            return r.roll(0, 2) == 0 ? 116 : 112;
        case 112:
            return r.roll(0, 1) == 0 ? 117 : 114;
        case 113:
        case 116:
            return type + 1;
        case 114:
        case 117:
            return 115;
        default:
            return type;
    }
}

}  // namespace

bool rises_once(int32_t type) {
    return type == 48 || type == 80 || type == 81 || type == 142 || type == 143;
}

int second_life_chance(const LastBlow& blow, FireRoll fire) {
    int chance = blow.art ? 45 : 90;
    if (fire == FireRoll::Burnt) chance /= 2;
    if (blow.bonus_undead) chance /= 2;
    if (blow.purple_potion) chance = 0;
    // 0x532C5A and 0x532CC1: six pieces of set 1 and eight of set 18 each take 30 percent times the difficulty.
    const float left = (100.0f - 30.0f * difficulty_factor(blow.difficulty)) * 0.01f;
    if (blow.set1 >= 6) chance = int(float(chance) * left);
    if (blow.set18 >= 8) chance = int(float(chance) * left);
    return std::max(chance, 0);
}

int32_t roll_next_body(Random& r, int32_t type, const LastBlow& blow) {
    const FireRoll fire = r.roll(0, blow.damage) < blow.fire ? FireRoll::Burnt : FireRoll::Missed;
    if (float(r.roll(0, 99)) < blow.exorcism) return 0;  // 0x532DEE
    const bool changes = type == 32 || (type >= 112 && type <= 117 && type != 115);
    if (!changes && !rises_once(type)) return 0;
    return r.roll(0, 100) < second_life_chance(blow, fire) ? next_body(r, type) : 0;
}

int second_life_health(Random& r, int max_health) {
    return std::max(1, max_health / (2 + r.below(3)));
}

}  // namespace sacred::rules
