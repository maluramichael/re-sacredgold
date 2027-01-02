#include "rules/item_sums.h"

#include <algorithm>

#include "gamedata/weapons.h"

namespace sacred::rules {
namespace {

// Bonus zählt allgemein: Gegnerklasse 0 oder 13; Heldentyp in Bits 8-11 0 oder 7 bis 15 (alle, 0x568B30 hat nur
// Fälle für 1 bis 6) oder der eigene, die Vampirin mit 6 für beide Gestalten.
bool bonus_counts(uint16_t condition, int hero_class) {
    const int opp = condition & 0xFF;
    if (opp != 0 && opp != 13) return false;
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

}  // namespace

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
    // Attributboni 815..820 -> a0, a2, a1, a3, a4, a5.
    const int attr_of_815[6] = {kStrength, kDexterity, kEndurance, kPhysRegen, kMagRegen, kCharisma};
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
            if (effect == 0 || !bonus_counts(v->bonus_condition[s], hero_class)) continue;
            const uint16_t cond = v->bonus_condition[s];
            const float value =
                scale ? scaled_bonus(v->bonus_value[s], attribute_by_byte(a0, scale)) : float(v->bonus_value[s]);
            if (add_to_all(n, skills, effect, value)) continue;
            if (effect >= 801 && effect <= 804) {
                const int kind = int(effect - 801);
                if (cond & 0x8000)
                    n.resist[kind] += value;
                else {
                    n.damage_min[kind] += value;
                    n.damage_max[kind] += value;
                }
            } else if (effect >= 805 && effect <= 808) {
                PerKind& m = (cond & 0x8000)   ? n.resist_mult
                             : (cond & 0x4000) ? n.weapon_mult
                             : (cond & 0x2000) ? n.spell_mult
                                               : n.mult;
                m[effect - 805] += value / 100.0f;
            } else if (effect == 813) {
                n.spell_regen += value;
            } else if (effect == 814) {
                n.art_regen += value;
            } else if (effect == 840) {
                n.luck += value;
            } else if (effect == 843) {
                n.experience += value;
            } else if (effect == 858) {
                n.magic_defence += value;
            } else if (effect == 859) {
                n.critical += value;
            } else if (effect < 200 || (effect >= 1000 && effect <= 1200)) {
                n.arts[int(effect)] += int(value);  // 0x57AC6E
            } else if (effect == 809) {
                n.attack_mult += value / 100.0f;
            } else if (effect == 810) {
                n.defense_mult += value / 100.0f;
            } else if (effect == 811) {
                n.speed += int(value);
            } else if (effect == 812) {
                n.pace += int(value);
            } else if (effect >= 815 && effect <= 820) {
                n.attributes[size_t(attr_of_815[effect - 815])] += int(value);
            } else if (effect >= 600 && effect <= 798) {
                const int id = int(effect) - 599;
                for (SkillSlot& sk : skills)
                    if (sk.id == id) sk.level = std::min(255, sk.level + int(value));
            }
        }
    }
    return n;
}

}  // namespace sacred::rules
