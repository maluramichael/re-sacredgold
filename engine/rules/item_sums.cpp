#include "rules/item_sums.h"

#include <algorithm>

#include "gamedata/weapons.h"

namespace sacred::rules {
namespace {

// 0x568B30 checks classes 1 to 6, counting both forms of the Vampiress as 6.
bool fits_wearer(uint16_t condition, int hero_class) {
    const int ht = (condition >> 8) & 0xF;
    return ht == 0 || ht >= 7 || ht == (hero_class == kVampiressNight ? int(kVampiressDay) : hero_class);
}

int attribute_by_byte(const std::array<int, kAttributes>& a, int byte) {
    switch (byte) {
        case 1:
            return a[kStrength];
        case 2:
            return a[kDexterity];
        case 3:
            return a[kEndurance];
        case 4:
            return a[kPhysRegen];
        case 5:
            return a[kMagRegen];
        case 6:
            return a[kCharisma];
        default:
            return 0;
    }
}

// 850 and 851 (0x57AB65, 0x57ABC4): each point takes a tenth from the speed of the clock. Below 0.2 or above 5 the
// original takes the normal speed (0x417640, 0x417680), so 8 points and more do nothing.
float slowed_clock(float speed, float value) {
    const float slowed = speed - value * 0.1f;
    return slowed < 0.2f || slowed > 5.0f ? 1.0f : slowed;
}

// The effects for everything of a kind at once (0x57A59C). They read no bit of the condition but class and foe.
bool add_to_all(ItemSums& n, std::vector<SkillSlot>& skills, uint32_t effect, float value) {
    const float share = value / 100.0f;
    switch (effect) {
        case 844:
            n.spells += int(value);
            return true;
        case 845:
            n.weapon_arts += int(value);
            return true;
        case 847:
            for (float& factor : n.resist_mult) factor += share;
            return true;
        case 848:
            n.attack_mult += share;
            n.defense_mult += share;
            return true;
        case 849:
            for (SkillSlot& skill : skills) skill.level = std::min(255, skill.level + int(value));
            return true;
        case 850:
            n.night_speed = slowed_clock(n.night_speed, value);
            return true;
        case 851:
            n.day_speed = slowed_clock(n.day_speed, value);
            return true;
        case 860:
            for (float& factor : n.mult) factor += share;
            return true;
        case 864:
            n.animals_are_foes = true;
            return true;
        default:
            return false;
    }
}

// 801 to 820 but 813 and 814: the values by kind of damage, attack, defence, tempo and attributes.
void add_value(ItemSums& n, const ItemEffect& e) {
    const auto [effect, cond, value] = e;
    // Attributboni 815..820 -> a0, a2, a1, a3, a4, a5.
    constexpr int kAttributeOf815[6] = {kStrength, kDexterity, kEndurance, kPhysRegen, kMagRegen, kCharisma};
    if (effect >= 801 && effect <= 804) {
        const size_t kind = effect - 801;
        if (cond & 0x8000) {
            n.resist[kind] += value;
        } else {
            n.damage_min[kind] += value;
            n.damage_max[kind] += value;
        }
    } else if (effect >= 805 && effect <= 808) {
        PerKind& m = (cond & 0x8000)   ? n.resist_mult
                     : (cond & 0x4000) ? n.weapon_mult
                     : (cond & 0x2000) ? n.spell_mult
                                       : n.mult;
        m[effect - 805] += value / 100.0f;
    } else if (effect == 809) {
        n.attack_mult += value / 100.0f;
    } else if (effect == 810) {
        n.defense_mult += value / 100.0f;
    } else if (effect == 811) {
        n.speed += int(value);
    } else if (effect == 812) {
        n.pace += int(value);
    } else if (effect >= 815 && effect <= 820) {
        n.attributes[size_t(kAttributeOf815[effect - 815])] += int(value);
    }
}

// The effects with a sum of their own; false for any other.
bool add_to_sum(ItemSums& n, uint32_t effect, float value) {
    switch (effect) {
        case 813:
            n.spell_regen += value;
            return true;
        case 814:
            n.art_regen += value;
            return true;
        case 840:
            n.luck += value;
            return true;
        case 843:
            n.experience += value;
            return true;
        case 858:
            n.magic_defence += value;
            return true;
        case 859:
            n.critical += value;
            return true;
        default:
            return false;
    }
}

void raise_skill(std::vector<SkillSlot>& skills, int id, int levels) {
    for (SkillSlot& skill : skills)
        if (skill.id == id) skill.level = std::min(255, skill.level + levels);
}

bool defer_bonus(ItemSums& n, const ItemEffect& e) {
    const int foe = e.condition & 0xFF;
    if (foe == 0 || foe == 13) return false;
    // 0x5690BC: the strike has a shorter switch than the equipment screen.
    if (e.id >= 801 && e.id <= 810) n.foe_bonuses.push_back(e);
    return true;
}

void add_effect(ItemSums& n, std::vector<SkillSlot>& skills, const ItemEffect& e) {
    const uint32_t effect = e.id;
    if (add_to_all(n, skills, effect, e.value) || add_to_sum(n, effect, e.value)) return;
    if (effect < 200 || (effect >= 1000 && effect <= 1200))
        n.arts[int(effect)] += int(e.value);  // 0x57AC6E
    else if (effect >= 600 && effect <= 798)
        raise_skill(skills, int(effect) - 599, int(e.value));
    else
        add_value(n, e);
}

void add_worn_effect(ItemEffects& n, uint32_t effect, float value) {
    switch (effect) {
        case 841:
            n.leech += value;
            break;
        case 842:
            n.sacrifice += value;
            break;
        case 846:
            n.split += value;
            break;
        case 852:
            n.terror += value;
            break;
        case 853:
            n.sight += value;
            break;
        case 855:
            n.cage += value;
            break;
        case 856:
            n.gold += value;
            break;
        case 861:
            n.stonewall += value;
            break;
        case 862:
            n.stun += value;
            break;
        case 863:
            n.exorcism += value;
            break;
        case 865:
            n.light += value;
            break;
        case 866:
            n.gold_shield += value;
            break;
        case 867:
            n.rage += value;
            break;
        case 868:
            n.alchemy += value;
            break;
        default:
            break;
    }
}

bool marks_effects(uint32_t effect) {
    return (effect >= 840 && effect <= 843) || effect == 846 || (effect >= 852 && effect <= 859) ||
           (effect >= 861 && effect <= 863) || (effect >= 865 && effect <= 867) || effect == 869;
}

}  // namespace

ItemSums bonuses_against(const CombatBlock& wearer, const CombatBlock& foe) {
    ItemSums sums;
    for (const ItemEffect& e : wearer.foe_bonuses) {
        const int target = e.condition & 0xFF;
        if (target == foe.creature_class || (target == 0x80 && foe.ranged) || (target == 0x81 && foe.mounted))
            add_value(sums, e);
    }
    return sums;
}

PerKind dominance_bonus(const std::vector<const ItemValues*>& items) {
    int count[kDamageKinds] = {};
    for (const ItemValues* v : items) {
        if (!v) continue;
        for (int pass = 0; pass < 2; ++pass) {
            int x[kDamageKinds];
            for (int i = 0; i < kDamageKinds; ++i) x[i] = pass ? int(v->resist[i]) : int(int16_t(v->damage_max[i]));
            for (int i = 0; i < kDamageKinds; ++i)
                if (x[i] != 0 && x[i] > x[(i + 1) % 4] && x[i] > x[(i + 2) % 4] && x[i] > x[(i + 3) % 4]) ++count[i];
        }
    }
    PerKind out{};
    for (int i = 0; i < kDamageKinds; ++i)
        if (count[i] > (i == kPhysical ? 7 : 5)) out[i] = 0.15f;
    return out;
}

ItemSums sum_items(const std::vector<const ItemValues*>& items, int hero_class, const std::array<int, kAttributes>& a0,
                   std::vector<SkillSlot>& skills) {
    ItemSums n;
    bool marked = false;
    for (const ItemValues* v : items) {
        if (!v) continue;
        for (int i = 0; i < kDamageKinds; ++i) {
            n.damage_min[i] += v->damage_min[i];
            n.damage_max[i] += v->damage_max[i];
            n.resist[i] += v->resist[i];
        }
        n.attack += v->attack;
        n.defense += v->defense;
        for (int s = 0; s < 8; ++s) {
            const uint32_t effect = v->bonus_effect[s] & 0xFFFF;
            const int scale = int((v->bonus_effect[s] >> 16) & 0xFF);
            if (effect == 0) continue;
            const float value =
                scale ? scaled_bonus(v->bonus_value[s], attribute_by_byte(a0, scale)) : float(v->bonus_value[s]);
            // 0x570ED0 without an opponent reads all slots. 868 alone never sets the marker at 0x57A5AC.
            add_worn_effect(n.effects, effect, value);
            const ItemEffect bonus{effect, v->bonus_condition[s], value};
            if (!fits_wearer(bonus.condition, hero_class) || defer_bonus(n, bonus)) continue;
            marked = marked || marks_effects(effect);
            add_effect(n, skills, bonus);
        }
    }
    if (!marked) n.effects = {};
    return n;
}

}  // namespace sacred::rules
