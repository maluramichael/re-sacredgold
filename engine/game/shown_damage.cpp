#include "game/shown_damage.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "game/arts.h"
#include "game/hero_character.h"
#include "gamedata/gamedata.h"
#include "rules/arts.h"

namespace sacred::game {
namespace {

using rules::PerKind;

constexpr float kBalanceGeschick = 200.0f;

struct Ends {
    PerKind least{}, most{};
};

float curve_of_skill(const HeroCharacter& hero, int skill, uint32_t curve) {
    for (const rules::SkillSlot& s : hero.block().skills)
        if (s.id == skill && s.level > 0)
            return rules::skill_curve(rules::Balance(hero.data().balance).curve(curve), s.level);
    return 0;
}

int attribute(const HeroCharacter& hero, int a) {
    return hero.block().attributes[size_t(a)];
}

// 0x563FD0 to 0x5641B0. The fixed weapons in the right hand of the Dark Elf, the Daemon and the Vampiress have class 0:
// halved here, though their strikes deal the whole damage.
Ends weapon_ends(const HeroCharacter& hero) {
    const HeroInventory& inv = hero.inventory();
    const InventoryItem* right = inv.item(inv.equipped(rules::kRightHand));
    const float share = two_weapons_held(inv) || (right && right->weapon_kind == 0) ? 0.5f : 1.0f;
    Ends e{hero.block().damage_min, hero.block().damage_max};
    for (float& v : e.least) v *= share;
    for (float& v : e.most) v *= share;
    return e;
}

// The thing in the left hand, else the right: 1013 and 1054 throw it.
Ends thrown_ends(const HeroCharacter& hero) {
    const HeroInventory& inv = hero.inventory();
    const InventoryItem* left = inv.item(inv.equipped(rules::kLeftHand));
    const InventoryItem* thing = left ? left : inv.item(inv.equipped(rules::kRightHand));
    if (!thing) return {};
    rules::CombatBlock b;
    thrown_damage(b, thing->values);
    Ends e;
    for (size_t k = 0; k < e.least.size(); ++k) {
        e.least[k] = b.damage_min[k] * b.damage_factor[k];
        e.most[k] = b.damage_max[k] * b.damage_factor[k];
    }
    return e;
}

// With a bow the arts of the kinds Rundum and Hardhit are the Wood Elf's (0x6A6550).
int art_with_bow(int id) {
    switch (id) {
        case 1057:
        case 1065:
        case 1069:
        case 1073:
        case 1078:
        case 1090:
            return 1061;
        case 1058:
        case 1066:
        case 1070:
        case 1074:
        case 1079:
        case 1091:
            return 1062;
        default:
            return id;
    }
}

// Base and step of the four kinds of a spell; for a weapon art those of the spell it casts (0x4D1E10). The spells of
// the Dark Elf's traps are not in rules/art_tables.inc, their numbers are from the exe's table 0x952A38.
bool spell_kinds(int art, int (&out)[4][2]) {
    struct Trap {
        int art;
        int kinds[4][2];
    };
    static const Trap traps[] = {{1049, {{6, 9}, {12, 18}, {0, 0}, {0, 0}}},
                                 {1050, {{0, 0}, {12, 18}, {0, 0}, {12, 18}}},
                                 {1052, {{4, 5}, {0, 0}, {0, 0}, {4, 5}}},
                                 {1044, {}},
                                 {1051, {}},
                                 {1053, {}}};
    for (const Trap& t : traps)
        if (t.art == art) {
            std::copy(&t.kinds[0][0], &t.kinds[0][0] + 8, &out[0][0]);
            return true;
        }
    const rules::SpellRecord* s = rules::known_spell(art == 1018 ? 8 : art == 1019 ? 51 : art);
    if (!s) return false;
    for (int k = 0; k < 4; ++k)
        for (int i = 0; i < 2; ++i) out[k][i] = s->pairs[k][i];
    return true;
}

PerKind spell_damage(const HeroCharacter& hero, int art, int level, const int (&kinds)[4][2]) {
    const rules::CombatBlock& b = hero.block();
    const PerKind& factor = art == 56 || art == 1018 ? b.damage_factor : b.spell_factor;
    float trap = 1;
    if (art == 1049 || art == 1050 || art == 1052)
        trap += (curve_of_skill(hero, 26, rules::bal::BA) + curve_of_skill(hero, 2, rules::bal::WK)) / 100.0f +
                float(attribute(hero, rules::kDexterity) + hero.sheet().stats.spent[size_t(rules::kDexterity)]) /
                    kBalanceGeschick;
    PerKind d{};
    for (size_t k = 0; k < d.size(); ++k)
        d[k] = std::floor(std::floor(float(kinds[k][0] + kinds[k][1] * level) * factor[k]) * trap);
    return d;
}

// The factor of the arts that strike with the weapon (0x4D1EB0), 0 for those that deal no damage with it.
float weapon_factor(const rules::WeaponArtRecord& a, int level) {
    auto in = [&a](int least, int most) { return a.id >= least && a.id <= most; };
    if (in(1005, 1006) || in(1021, 1023) || in(1026, 1029) || in(1034, 1037) || in(1042, 1048) || a.id == 1082 ||
        a.id == 1089 || a.id == 1094 || in(1097, 1100))
        return 0;
    const float l = float(level);
    switch (a.id) {
        case 1003:
        case 1008:
        case 1083:
            return l * a.b_step + a.b_base;
        case 1007:
            return 1;
        case 1010:
            return l * 0.1f + 1;
        case 1024:
        case 1025:
            return a.b_step != 0 ? std::sqrt(l) / a.b_step + a.b_base : 0;
        case 1041:
            return ((l * 0.1f + 1.5f) * 100 - 99.5f) * 0.01f;
        default:
            return l * a.factor_step + a.factor_base;
    }
}

// The four damages of the arts that do not strike with the weapon (the switch at 0x6A6ACD).
std::optional<PerKind> own_damage(const HeroCharacter& hero, const rules::WeaponArtRecord& a, int level) {
    const float first = float(level) * a.factor_step + a.factor_base;
    const float second = float(level) * a.b_step + a.b_base;
    const PerKind& m = hero.block().damage_factor;
    const float wk = curve_of_skill(hero, 2, rules::bal::WK) / 100.0f;
    const float gun = 1.0f + float(attribute(hero, rules::kDexterity)) / kBalanceGeschick + wk;  // 0x4D21C0
    // Order of the values: physical, fire, magic, poison.
    switch (a.id) {
        case 1014:
        case 1015:
        case 1031:
            return PerKind{};
        case 1016:
            return PerKind{(float(attribute(hero, rules::kStrength)) / kBalanceGeschick + wk + 1) * first};
        case 1030:
            return PerKind{first};
        case 1032:
            return PerKind{0, second};
        case 1033:
            return PerKind{first * 10};
        case 1085:
            return PerKind{0, second * m[rules::kFire] * gun};
        case 1086:
        case 1087:
            return PerKind{first * m[rules::kPhysical] * gun, second * m[rules::kFire] * gun};
        case 1101:
            return PerKind{0, 0, 0, first * m[rules::kPoison]};
        case 1102:
            return PerKind{0, first * m[rules::kFire]};
        case 1103:
            return PerKind{first, 0, second * m[rules::kMagic]};
        default:
            return std::nullopt;
    }
}

Ends weapon_art_ends(const HeroCharacter& hero, const rules::WeaponArtRecord& a, int level) {
    if (const std::optional<PerKind> own = own_damage(hero, a, level)) return {*own, *own};
    Ends e = a.id == 1013 || a.id == 1054 ? thrown_ends(hero) : weapon_ends(hero);
    const float factor = weapon_factor(a, level);
    for (float& v : e.least) v *= factor;
    for (float& v : e.most) v *= factor;
    return e;
}

}  // namespace

bool two_weapons_held(const HeroInventory& inv) {
    const InventoryItem* right = inv.item(inv.equipped(rules::kRightHand));
    const InventoryItem* left = inv.item(inv.equipped(rules::kLeftHand));
    const InventoryItem* held = right ? right : left;
    return (held && held->weapon_kind == 8) || (right && left && left->category != rules::cat::Shield);
}

ShownDamage shown_weapon_damage(const HeroCharacter& hero) {
    const Ends e = weapon_ends(hero);
    ShownDamage d;
    for (size_t k = 0; k < d.least.size(); ++k) {
        d.least[k] = e.least[k] + 0.5f;
        d.most[k] = e.most[k] + 0.5f;
        d.total_least += int(d.least[k]);  // cut kind by kind (0x6AB66F)
        d.total_most += int(d.most[k]);
    }
    return d;
}

ShownDamage shown_art_damage(const HeroCharacter& hero) {
    ShownDamage d;
    const ArtBar& bar = hero.art_bar();
    const int slot = std::clamp(bar.selected, 0, 4);
    const HeroArt* art = find_art(hero, bar.ids[slot]);
    if (!art) return d;
    const int level = (std::max)(1, int(art->level) + int(art->temp_level));
    const int id = hero_input_with_hands(hero.sheet(), hero.inventory()).ranged ? art_with_bow(art->id) : art->id;
    int kinds[4][2] = {};
    if (spell_kinds(id, kinds)) {
        d.least = d.most = spell_damage(hero, id, level, kinds);
    } else if (const rules::WeaponArtRecord* a = rules::known_weapon_art(id)) {
        const Ends e = weapon_art_ends(hero, *a, level);
        for (size_t k = 0; k < d.least.size(); ++k) {
            d.least[k] = e.least[k] + 0.5f;
            d.most[k] = e.most[k] + 0.5f;
        }
    } else {
        return d;
    }
    float least = 0.5f, most = 0.5f;
    for (size_t k = 0; k < d.least.size(); ++k) {
        least += d.least[k];
        most += d.most[k];
    }
    d.total_least = int(least);
    d.total_most = int(most);
    return d;
}

}  // namespace sacred::game
