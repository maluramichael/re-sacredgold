#include "rules/gear_burden.h"

#include <algorithm>

#include "gamedata/gamedata.h"
#include "rules/item_rules.h"
#include "rules/types.h"

namespace sacred::rules {

Speeds start_speeds(int creature_type) {
    return creature_type == kWoodElf ? Speeds{100, 100, 120} : Speeds{};
}

int lowest_speed(int creature_type) {
    return creature_type == kWoodElf ? 80 : 100;
}

int within_speed_limits(int speed, int creature_type) {
    return std::clamp(speed, lowest_speed(creature_type), kTopSpeed);
}

ArmourPiece armour_piece(const GameData& g, const ItemValues& v) {
    const WeaponModTemplate* t = find_template_for_item(g.wpmod, g.weapons, v.type);
    const uint32_t weight = t ? t->words[6] : 0;
    return {v.level, weight < 1000 ? int(weight) : 0};  // 0x57A076: 1000 and more count as none
}

GearBurden gear_burden(const GameData& g, const std::vector<const ItemValues*>& worn) {
    constexpr int kOtherWeapon = 27;  // shares the branch of the weapons (table 0x57D560)
    GearBurden burden;
    for (const ItemValues* v : worn) {
        if (!v || v->type >= g.items.size()) continue;
        const int category = g.items[v->type].category();
        if (category == cat::Weapon || category == kOtherWeapon)
            burden.weapon_level = std::max(burden.weapon_level, int(v->level));
        else if (is_armour(category))
            burden.armour.push_back(armour_piece(g, *v));
    }
    return burden;
}

double weapon_speed_share(int item_level, int wearer_level, int skill_level) {
    if (item_level <= wearer_level + skill_level) return 1;
    const double q = double(skill_level + wearer_level + 9) / double(item_level + 9);
    return q * q;
}

double armour_pace_share(const ArmourPiece& piece, int wearer_level, int skill_level) {
    return 1 - (1 - weapon_speed_share(piece.level, wearer_level, skill_level)) * piece.weight * 0.01;
}

double armour_pace_share(const GearBurden& burden, int wearer_level, int skill_level) {
    double worst = 1;
    for (const ArmourPiece& piece : burden.armour)
        worst = std::min(worst, armour_pace_share(piece, wearer_level, skill_level));
    return worst;
}

}  // namespace sacred::rules
