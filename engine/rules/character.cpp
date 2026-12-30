#include "rules/character.h"

#include <algorithm>
#include <cmath>

#include "gamedata/creatures.h"
#include "gamedata/hero_template.h"
#include "gamedata/weapons.h"
#include "rules/combat.h"

namespace sacred::rules {

// ---- Stufen und Erfahrung -----------------------------------------------------------------------------------

uint32_t experience_for_level(int level) {
    if (level < 1) return 0;
    const int64_t l = std::min(level, kMaxLevel);
    const int64_t n = l * l * l * l + 40 * l * l * l + 150 * l * l + 200 * l - 90;
    return static_cast<uint32_t>((n / 100) * 100);
}

int level_for_experience(uint32_t experience) {
    int level = 1;
    while (level < kMaxLevel && experience >= experience_for_level(level)) ++level;
    return level;
}

uint32_t experience_to_next_level(uint32_t experience) {
    const int level = level_for_experience(experience);
    if (level >= kMaxLevel) return 0;
    return experience_for_level(level) - experience;
}

uint32_t clamp_experience(uint64_t experience) {
    const uint64_t cap = uint64_t(experience_for_level(kMaxLevel)) - 1;
    return static_cast<uint32_t>(std::min(experience, cap));
}

int skill_points_for_level(int n) {
    return (std::max(0, n) + 1) / 2;  // das Original rechnet n * 0,5 + 0,5 und schneidet ab (0x57EDDE)
}

int skills_opened(const Balance& b, int from_level, int to_level) {
    int n = 0;
    for (int k = 0; k < 6; ++k) {
        const int at = b.i(bal::skilllearn, k);
        if (at > from_level && at <= to_level) ++n;
    }
    return n;
}

LevelPoints points_for_levels(const Balance& b, int from_level, int to_level, int held, int to_learn) {
    LevelPoints p;
    for (int level = from_level + 1; level <= to_level; ++level) {
        p.attribute += 1;
        p.skill += skill_points_for_level(held + to_learn + skills_opened(b, from_level, level));
    }
    p.to_learn = skills_opened(b, from_level, to_level);
    return p;
}

std::vector<int> learnable_skills(const CreatureRecord& class_record, const std::vector<SkillSlot>& held) {
    std::array<int, 16> list{};
    for (size_t i = 0; i < list.size(); ++i) list[i] = class_record.skills_extra[i];
    for (const SkillSlot& s : held)
        for (int& id : list)
            if (id == s.id) {
                id = 0;
                break;
            }
    std::vector<int> out;
    for (int id : list)
        if (id && int(out.size()) < kSkillSlots) out.push_back(id);
    return out;
}

// ---- Fertigkeitskurve ---------------------------------------------------------------------------------------

float skill_curve(const SkillCurve& c, int level) {
    if (level < 1 || c.s == 0) return 0;
    const double t = double(level - 1) / double(c.s);
    const double v = double(c.off) + 2.0 * (double(c.w) - double(c.off)) * (1.0 - 1.0 / (1.0 + t));
    return static_cast<float>(v);  // auf dem x87 gerechnet, als float gespeichert
}

// ---- Attribute ----------------------------------------------------------------------------------------------

float level_factor(float bal_stat_off, int level) {
    return (156.0f - bal_stat_off) * float(level) / 156.0f + bal_stat_off + 9.0f;
}

int grown_attribute(int base, int level, int spent, int items) {
    const int v = spent + base + (base * (level - 1)) / 10 + items;
    return std::max(0, v);
}

int npc_skill_slots(int level) {
    if (level < 3) return 0;
    if (level <= 6) return 1;
    if (level <= 20) return 2;
    if (level <= 35) return 3;
    return 8;
}

// ---- Leben --------------------------------------------------------------------------------------------------

int base_health(int b0, int b3, int a0, int a3, int level) {
    const int s = b0 + b3 + ((level - 1) * b0) / 10 + ((level - 1) * b3) / 10;
    if (s <= 0) return 0;
    const double g = 1.5 + 0.0039963233 * double(std::max(0, 60 - b0 - b3));
    const double v = std::pow(double(s), g) * double(a0 + a3) / double(s) * 10.0 / 31.0;
    return static_cast<int>(v);
}

float health_level_curve(const Balance& b, int level) {
    float s[5], w[5];
    for (int k = 0; k < 5; ++k) {
        s[k] = b.f(bal::HP_sw + 8u * uint32_t(k));
        w[k] = b.f(bal::HP_sw + 8u * uint32_t(k) + 4u);
    }
    int i = 3;
    for (int k = 0; k < 3; ++k)
        if (s[k] <= float(level) && float(level) <= s[k + 1]) {
            i = k;
            break;
        }
    // Eigenheit des Originals: Steigung mal L plus Bandanfang, ohne L - s[i].
    const float slope = (w[i + 1] - w[i]) / (s[i + 1] - s[i]);
    return float(level) * slope + w[i];
}

int max_health(const Balance& b, const HealthInput& in) {
    const int a0 = in.a0, a3 = in.a3;
    int m = base_health(in.b0, in.b3, a0, a3, in.level);
    if (in.constitution > 0) {
        const float v = skill_curve(b.curve(bal::HP_VW), in.constitution);
        m = static_cast<int>(double(m) * double(v) * 0.01 + double(m));
    }
    if (in.boss || in.champion) {
        float f = in.boss ? b.f(bal::HPFakBoss) : b.f(bal::HPFakChamp);
        if (in.creature_type == 701 || in.creature_type == 137 || in.creature_type == 53) f *= 3.0f;
        if (in.creature_class == 10 && in.creature_type != 137 && in.creature_type != 701)
            f *= in.difficulty == Difficulty::Bronze ? 1.8f : in.difficulty == Difficulty::Silver ? 2.8f : 4.0f;
        m = static_cast<int>(float(m) * f);
    }
    if (in.item_104) m = m * 104 / 100;
    if (m == 0) m = 100;
    if (!in.hero) {
        const float f = health_level_curve(b, in.level) * b.row_f(bal::ProzHP, in.difficulty);
        m = static_cast<int>(float(m) * f);
    }
    return m;
}

// ---- Regeneration -------------------------------------------------------------------------------------------

int regeneration_value(int a3, float constitution_factor, Difficulty d, bool hostile_creature) {
    float v = 2.0f * float(a3);
    if (hostile_creature && d == Difficulty::Platinum) v = std::floor(1.5f * float(a3));
    if (hostile_creature && d == Difficulty::Niobium) v = float(a3);
    return static_cast<int>(v * constitution_factor);
}

int regeneration_rate(const Balance& b, RegenSituation s) {
    switch (s) {
        case RegenSituation::InFight:
            return b.i(bal::RegInFight);
        case RegenSituation::EnemyNear:
            return b.i(bal::RegEnemyNear);
        default:
            return b.i(bal::RegNoEnemy);
    }
}

int RegenAccumulator::tick(int value, int rate, float dt, int health, int max_h) {
    if (health <= 0 || health >= max_h) {
        acc = 0;
        return 0;
    }
    acc = static_cast<int>(float(acc) + float(value) * float(rate) * dt);
    if (acc < 4096) return 0;
    const int gain = acc >> 12;
    acc &= 0x3FF;
    return gain;
}

// ---- Widerstände, A, D ---------------------------------------------------------------------------------------

std::array<int, kAttributes> attributes_of(const StatInput& in) {
    std::array<int, kAttributes> a{};
    for (int i = 0; i < kAttributes; ++i) a[i] = grown_attribute(in.base[i], in.level, in.spent[i], in.item_attr[i]);
    return a;
}

PerKind resistances(const Balance& b, const StatInput& in, const std::array<int, kAttributes>& a, const PerKind& flat,
                    float armor_skill, const PerKind& factor_add) {
    const float F = level_factor(b.f(bal::BalStatOff), in.level);
    const float raw[kDamageKinds] = {float(a[kPhysRegen] + a[kEndurance]), float(a[kDexterity]), float(a[kMagRegen]),
                                     float(a[kCharisma] + a[kEndurance])};
    const float endurance_part =
        F * float(in.base[kEndurance]) / 10.0f + float(in.spent[kEndurance]) + float(in.item_attr[kEndurance]);
    PerKind r{};
    for (int k = 0; k < kDamageKinds; ++k) {
        const float base = raw[k] / b.f(bal::BalanceResPh, k) + flat[k];
        const float factor = 1.0f + endurance_part / b.f(bal::BalCharR, k) + armor_skill / 100.0f + factor_add[k];
        r[k] = std::max(0.0f, base * factor);
    }
    return r;
}

PerKind attribute_damage_parts(const Balance& b, const StatInput& in, bool ranged) {
    const float F = level_factor(b.f(bal::BalStatOff), in.level);
    auto part = [&](int i) { return F * float(in.base[i]) / 10.0f; };
    auto flat = [&](int i) { return float(in.spent[i] + in.item_attr[i]); };
    const int p = ranged ? kDexterity : kStrength;
    PerKind r{};
    r[kPhysical] = (part(p) + flat(p)) / b.f(bal::BalCharD, 0);
    r[kFire] = (F * float(in.base[kStrength] + in.base[kDexterity]) / 10.0f +
                2.0f * float(in.spent[kStrength] + in.spent[kDexterity]) + float(in.item_attr[kStrength]) +
                float(in.item_attr[kDexterity])) /
               b.f(bal::BalCharD, 1);
    r[kMagic] = (part(kMagRegen) + flat(kMagRegen)) / b.f(bal::BalCharD, 2);
    r[kPoison] = (F * float(in.base[kEndurance] + in.base[kCharisma]) / 10.0f +
                  2.0f * float(in.spent[kEndurance] + in.spent[kCharisma]) + float(in.item_attr[kEndurance]) +
                  float(in.item_attr[kCharisma])) /
                 b.f(bal::BalCharD, 3);
    return r;
}

float base_attack(const std::array<int, kAttributes>& a) {
    return (float(a[kStrength]) * 50.0f + float(a[kDexterity]) * 50.0f) / 100.0f;
}

float base_defense(const std::array<int, kAttributes>& a) {
    return (float(a[kStrength]) * 20.0f + float(a[kDexterity]) * 80.0f) / 100.0f;
}

float scaled_bonus(int value, int attribute) {
    return float(value * attribute) * 0.01f;
}

// ---- Fertigkeiten im Block --------------------------------------------------------------------------------

namespace {

// m += v * 0,01 mit dem float 0,01 der Exe (0x890CB0, knapp unter 0,01): das Produkt bleibt auf dem x87, nur
// die Summe wird als float gespeichert (0x566070; belegt an Typ 51: 200 * 4,2599998 = 851).
void add_pct(float& m, float v) {
    m = static_cast<float>(double(m) + double(v) * double(0.01f));
}

bool is_weapon_skill(int id) {
    return id == 3 || id == 4 || id == 5 || id == 6 || id == 7 || id == 13 || id == 24;
}

// Kurven der Waffenfertigkeiten (AW, SP).
void weapon_skill_curves(int id, uint32_t& aw, uint32_t& sp) {
    switch (id) {
        case 3:
            aw = bal::STK_AW;
            sp = bal::STK_SP;
            break;
        case 4:
            aw = bal::SK_AW;
            sp = bal::SK_SP;
            break;
        case 5:
            aw = bal::AK_AW;
            sp = bal::AK_SP;
            break;
        case 6:
            aw = bal::BK_AW;
            sp = bal::BK_SP;
            break;
        case 7:
            aw = bal::FEK_AW;
            sp = bal::FEK_SP;
            break;
        case 13:
            aw = bal::KK_AW;
            sp = bal::KK_SP;
            break;
        default:
            aw = bal::FK_AW;
            sp = bal::FK_SP;
            break;
    }
}

struct SkillEffects {
    float damage = 0;   // +0xA6, alle Arten (Fertigkeit 2)
    float attack = 0;   // +0xE6
    float defense = 0;  // +0xEA
    float speed = 0;    // Angriffstempo
    float armor[kDamageKinds] = {};
    int constitution = 0;
};

// Fertigkeiten wie 0x566070: jede Kurve addiert v/100 zu ihrem Faktor (belegt an den Kreaturen 51, 200, 32:
// Summe, nicht Produkt). Waffenfertigkeiten nur, wenn active_weapon_skill passt.
SkillEffects apply_skills(const Balance& b, const std::vector<SkillSlot>& skills, int active_weapon_skill, bool shield,
                          float attack0 = 1.0f, float defense0 = 1.0f) {
    SkillEffects e;
    e.attack = attack0;  // Faktoren starten bei 1 (+ Items) und nehmen jede Fertigkeit einzeln als float auf
    e.defense = defense0;
    for (const SkillSlot& s : skills) {
        if (s.id <= 0 || s.level <= 0) continue;
        if (is_weapon_skill(s.id)) {
            if (s.id != active_weapon_skill) continue;
            uint32_t aw = 0, sp = 0;
            weapon_skill_curves(s.id, aw, sp);
            add_pct(e.attack, skill_curve(b.curve(aw), s.level));
            e.speed += skill_curve(b.curve(sp), s.level);
            continue;
        }
        switch (s.id) {
            case 2:
                add_pct(e.damage, skill_curve(b.curve(bal::WK), s.level));
                break;
            case 8:
                add_pct(e.attack, skill_curve(b.curve(bal::W_AW), s.level));
                add_pct(e.defense, skill_curve(b.curve(bal::W_VW), s.level));
                break;
            case 9:
                add_pct(e.defense, skill_curve(b.curve(shield ? bal::PS : bal::P), s.level));
                break;
            case 10:
                e.constitution = s.level;
                break;
            case 11: {
                const uint32_t k[4] = {bal::R_Ph, bal::R_Fe, bal::R_Ma, bal::R_Gi};
                for (int i = 0; i < kDamageKinds; ++i) e.armor[i] = skill_curve(b.curve(k[i]), s.level);
                break;
            }
            default:
                break;
        }
    }
    return e;
}

float times_factor(float v, float f) {
    // __ftol nur, wenn der Faktor nicht 1 ist (0x568D70).
    // Das Produkt bleibt auf dem x87 (doppelt genau): 100 * 1,4299999 gibt 142, nicht 143.
    return f == 1.0f ? v : float(static_cast<int>(double(v) * double(f)));
}

}  // namespace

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

// Was die Gegenstände einer Figur beitragen (0x5796A0, Schleife über die Ausrüstung).
struct ItemSums {
    PerKind damage_min{}, damage_max{}, resist{};
    // 805..808 je nach Bedingungsbit: mult Waffen und Zauber (+0x96), 0x4000 nur Waffen (+0xA6), 0x2000 nur Zauber
    // (+0xB6), 0x8000 auf den Faktor des Widerstands (+0xD6).
    PerKind mult{}, weapon_mult{}, spell_mult{}, resist_mult{};
    float attack = 0, defense = 0, attack_mult = 0, defense_mult = 0;
    int speed = 0, pace = 0;
    std::array<int, kAttributes> attributes{};
    float spell_regen = 0, art_regen = 0;          // 813, 814 in Prozent
    float luck = 0, experience = 0, critical = 0;  // 840, 843, 859
    float magic_defence = 0;                       // 858
    std::map<int, int> arts;                       // Wirkung unter 200 oder ab 1000: Bonusstufen der Kunst
};

// Übergewicht einer Art (0x5711F0): mehr als 7 Stücke, bei denen der physische Schaden (oder Widerstand) die drei
// anderen übertrifft, bei den anderen Arten mehr als 5, geben 15 % auf den Faktor dieses Widerstands.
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

// a0: Attribute ohne Itemboni (die Skalierung der Boni liest sie). skills nehmen die Stufen der Gegenstände auf.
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

}  // namespace

// ---- Kreaturblock -------------------------------------------------------------------------------------------

int weapon_skill_for(int weapon_class, int family, bool two_weapons) {
    if (two_weapons) return 6;
    if (weapon_class == 10 || family == 10) return 13;
    if (weapon_class == 0) return 24;
    if (family < 5) return 4;
    if (family == 5 || family == 6 || family == 22) return 5;
    if (family == 21 || family == 23 || family == 24) return 3;
    if (weapon_class == 7 || weapon_class == 12 || weapon_class == 13 || weapon_class == 14) return 7;
    return 0;
}

CombatBlock compute_creature_block(const Balance& b, const CreatureRecord& c, int level, Difficulty d, bool boss,
                                   bool champion, const CreatureGear& gear) {
    CombatBlock k;
    k.level = std::max(1, level);
    k.hero = c.creature_class == 1;
    k.creature_type = int(c.id);
    k.creature_class = c.creature_class;
    k.boss = boss;
    k.champion = champion;
    StatInput in;
    in.level = k.level;
    for (int i = 0; i < kAttributes; ++i) in.base[i] = c.base[i];

    // NPC-Fertigkeiten: die ersten n Plätze (+0x14, +0x15, dann +0x16 ...) auf Stufe floor(L / 3).
    std::vector<SkillSlot> skills;
    const int n = npc_skill_slots(k.level);
    for (int i = 0; i < n && i < 18; ++i) {
        const int id = i < 2 ? c.skills[i] : c.skills_extra[i - 2];
        skills.push_back({id, k.level / 3});
    }
    const ItemSums items = sum_items(gear.items, 0, attributes_of(in), skills);
    in.item_attr = items.attributes;
    k.attributes = attributes_of(in);
    const auto& a = k.attributes;

    // Kreaturboni: Art 1..7 wählt die Größe s, Ziel 1..4 Schaden (nur unbewaffnet), 5..8 Widerstand.
    PerKind flat_res{};
    for (int j = 0; j < 6; ++j) {
        const int kind = c.bonus_kind[j], target = c.bonus_target[j];
        if (kind < 1 || kind > 7 || target < 1 || target > 8 || c.bonus_class[j] != 0) continue;
        const int src[7] = {a[kStrength],  a[kEndurance], a[kPhysRegen], a[kMagRegen],
                            a[kDexterity], a[kCharisma],  k.level};
        const float x = float(c.bonus_value[j]) * float(src[kind - 1]) / 100.0f;
        if (target <= 4) {
            if (gear.armed) continue;
            k.damage_max[target - 1] += x;
            k.damage_min[target - 1] += x / 2.0f + 1.0f;
        } else {
            flat_res[target - 5] += x;
        }
    }
    if (!gear.armed && k.damage_max[kPhysical] <= 0) {
        k.damage_max[kPhysical] = 0.15f * float(2 * a[kStrength] + a[kDexterity]) + float(k.level) / 2.0f;
        k.damage_min[kPhysical] = 0.175f * float(a[kStrength] + a[kDexterity]) + float(k.level) / 2.0f;
    }

    // Von den Waffenfertigkeiten wirkt nur die zu dem, was die Kreatur hält (unbewaffnet Faustkampf 24).
    const SkillEffects e =
        apply_skills(b, skills, gear.weapon_skill, false, 1.0f + items.attack_mult, 1.0f + items.defense_mult);

    const PerKind parts = attribute_damage_parts(b, in, gear.ranged);
    for (int i = 0; i < kDamageKinds; ++i) {
        k.damage_factor[i] = 1.0f + items.mult[i] + items.weapon_mult[i] + parts[i] + e.damage;
        k.damage_min[i] = (k.damage_min[i] + items.damage_min[i]) * k.damage_factor[i];
        k.damage_max[i] = (k.damage_max[i] + items.damage_max[i]) * k.damage_factor[i];
        flat_res[i] += items.resist[i];
    }
    float armor = 0;
    for (float v : e.armor) armor = std::max(armor, v);  // vermutet: eine Kurve je Art, hier gleich behandelt
    k.resistance = resistances(b, in, a, flat_res, 0, items.resist_mult);
    if (armor > 0)
        for (int i = 0; i < kDamageKinds; ++i) k.resistance[i] *= 1.0f + e.armor[i] / 100.0f;
    k.attack_factor = e.attack;
    k.defense_factor = e.defense;
    k.attack = times_factor(base_attack(a) + items.attack, k.attack_factor);
    k.defense = times_factor(base_defense(a) + items.defense, k.defense_factor);
    k.attack_speed = std::clamp(140 + items.speed + int(e.speed), 100, 220);
    // Gegenstände über der eigenen Stufe bremsen (0x57C6BB..0x57C7A0).
    int asked = 0, practised = 0;
    for (const ItemValues* v : gear.items)
        if (v) asked = std::max(asked, int(v->required_level));
    for (const SkillSlot& sk : skills)
        if (sk.id == gear.weapon_skill) practised = sk.level;
    k.attack_speed = attack_speed_item_penalty(k.attack_speed, asked, k.level, practised);
    k.pace = 130;
    if (!k.hero && (d == Difficulty::Platinum || d == Difficulty::Niobium)) {
        k.attack_speed = d == Difficulty::Platinum ? 170 : 200;
        k.pace = d == Difficulty::Platinum ? 160 : 190;
    }
    HealthInput h;
    h.b0 = c.base[kStrength];
    h.b3 = c.base[kPhysRegen];
    h.a0 = a[kStrength];
    h.a3 = a[kPhysRegen];
    h.level = k.level;
    h.constitution = e.constitution;
    h.hero = k.hero;
    h.boss = boss;
    h.champion = champion;
    h.creature_type = k.creature_type;
    h.creature_class = k.creature_class;
    h.difficulty = d;
    k.max_health = max_health(b, h);
    for (int kind = 0; kind < kDamageKinds; ++kind)
        for (int dd = 0; dd < kDifficulties; ++dd) k.damping[size_t(kind * kDifficulties + dd)] = c.damping[kind][dd];
    return k;
}

// ---- Heldenblock --------------------------------------------------------------------------------------------

CombatBlock compute_hero_block(const Balance& b, const CreatureRecord& class_record, const HeroInput& in) {
    CombatBlock k;
    k.hero = true;
    k.level = std::max(1, in.stats.level);
    k.creature_type = in.hero_class;
    k.creature_class = 1;
    StatInput st = in.stats;
    st.level = k.level;
    // Attribute vor den Itemboni (die Skalierung der Boni liest sie, 0x568C40).
    StatInput plain = st;
    plain.item_attr = {};
    const std::array<int, kAttributes> a0 = attributes_of(plain);

    std::vector<SkillSlot> skills = in.skills;
    ItemSums items = sum_items(in.equipped, in.hero_class, a0, skills);
    // Sets nach den Items (0x5711F0 nach der Item-Schleife): Attribute zählen in alles Folgende, Fertigkeiten in die
    // Kurven (nur auf belegte Plätze, 0x5827E0).
    const SetSums& sets = in.sets;
    for (int i = 0; i < kAttributes; ++i)
        st.item_attr[size_t(i)] += items.attributes[size_t(i)] + sets.attributes[size_t(i)];
    for (const auto& bonus : sets.skills)
        for (SkillSlot& sk : skills)
            if (sk.id == bonus.first) sk.level = std::min(255, sk.level + bonus.second);
    k.attributes = attributes_of(st);
    k.skills = skills;
    const auto& a = k.attributes;
    PerKind resist_factor{};
    const PerKind dominant = dominance_bonus(in.equipped);
    for (int i = 0; i < kDamageKinds; ++i) {
        resist_factor[i] = items.resist_mult[i] + sets.resist_factor[i] + dominant[i];
        items.resist[i] += sets.resist[i];
    }
    if (sets.strength_damage) {  // Set 24
        // NOLINTNEXTLINE(bugprone-integer-division): ganzzahlig geteilt wie die Exe
        const float add = float(a[kStrength] * sets.strength_damage / 100);
        items.damage_min[kPhysical] += add;
        items.damage_max[kPhysical] += add;
    }
    if (sets.equalize) {  // Sets 33..38 ersetzen, was die Items gaben (0x575CA3)
        for (int i = 0; i < kDamageKinds; ++i) {
            // NOLINTNEXTLINE(bugprone-integer-division): ganzzahlig geteilt wie die Exe
            items.damage_min[i] = float(a[kStrength] / 2);
            items.damage_max[i] = float(a[kStrength]);
            items.resist[i] = float(a[kEndurance]);
        }
    }
    const SkillEffects e = apply_skills(b, skills, in.weapon_skill, in.shield, 1.0f + items.attack_mult + sets.attack,
                                        1.0f + items.defense_mult + sets.defense);
    const PerKind parts = attribute_damage_parts(b, st, in.ranged);
    for (int i = 0; i < kDamageKinds; ++i) {
        k.damage_factor[i] =
            1.0f + items.mult[i] + items.weapon_mult[i] + sets.damage[i] + sets.weapon[i] + parts[i] + e.damage;
        k.damage_min[i] = items.damage_min[i] * k.damage_factor[i];
        k.damage_max[i] = items.damage_max[i] * k.damage_factor[i];
    }
    // Zauber (0x57B3FE, 0x566479): Items, der Magieanteil der Attribute und Magiekunde (14) für jede Art, ohne
    // Waffenkunde.
    float lore = 0;
    for (const SkillSlot& s : skills)
        if (s.id == 14 && s.level > 0) lore = skill_curve(b.curve(bal::MK), s.level) * 0.01f;
    for (int i = 0; i < kDamageKinds; ++i)
        k.spell_factor[i] =
            1.0f + items.mult[i] + items.spell_mult[i] + sets.damage[i] + sets.spell + parts[kMagic] + lore;
    k.resistance = resistances(b, st, a, items.resist, 0, resist_factor);
    for (int i = 0; i < kDamageKinds; ++i) k.resistance[i] *= 1.0f + e.armor[i] / 100.0f;
    k.attack_factor = e.attack;
    k.defense_factor = e.defense;
    k.attack = times_factor(base_attack(a) + items.attack, k.attack_factor);
    k.defense = times_factor(base_defense(a) + items.defense, k.defense_factor);
    // Die Nachtform der Vampirin nimmt vor den Grenzen 15 von den Tempi (0x57CA2E), der Gang hält dann mindestens 100
    // (0x57D2A8).
    const int night = in.night_form ? 15 : 0;
    k.attack_speed = std::clamp(140 + items.speed + sets.attack_speed + int(e.speed) - night, 100, 220);
    k.pace = 130 + items.pace;
    if (sets.pace_factor > 0) k.pace = static_cast<int>(float(k.pace) * sets.pace_factor);
    if (in.night_form) k.pace = std::max(100, k.pace - night);
    k.art_bonus = std::move(items.arts);
    k.set_art_bonus = sets.arts;
    k.all_art_bonus = sets.all_arts;
    k.spell_regen_bonus = items.spell_regen + sets.spell_regen * 100.0f;
    k.art_regen_bonus = items.art_regen;
    // NOLINTNEXTLINE(bugprone-incorrect-roundings): wie die Exe: 0,5 addieren und abschneiden
    k.luck = static_cast<int>(items.luck * (1.0f + sets.luck) + 0.5f);
    k.experience_percent = items.experience;
    k.experience_factor = 1.0f + sets.experience;
    k.critical = items.critical + sets.critical;
    k.magic_defence = items.magic_defence + sets.magic_defence;
    HealthInput h;
    h.b0 = class_record.base[kStrength];
    h.b3 = class_record.base[kPhysRegen];
    h.a0 = a[kStrength];
    h.a3 = a[kPhysRegen];
    h.level = k.level;
    h.constitution = e.constitution;
    h.hero = true;
    k.max_health = max_health(b, h);
    if (sets.health_percent > 0) k.max_health = k.max_health * (100 + int(sets.health_percent)) / 100;
    return k;
}

// ---- Schwierigkeit ------------------------------------------------------------------------------------------

DifficultyRules difficulty_rules(const Balance& b, Difficulty d) {
    DifficultyRules r;
    r.proz_aw = b.row_f(bal::ProzAW, d);
    r.proz_hp = b.row_f(bal::ProzHP, d);
    r.proz_dmg = b.row_f(bal::ProzDmg, d);
    r.proz_res = b.row_f(bal::ProzRes, d);
    r.proz_exp = b.row_f(bal::ProzExp, d);
    r.off_level = b.row_i(bal::OffLevel, d);
    r.level_kap = b.row_i(bal::LevelKap, d);
    r.off_level_proz = b.row_i(bal::OffLevelProz, d);
    r.base_off_level = b.row_i(bal::BaseOffLevel, d);
    return r;
}

int scale_level(int level, int off_level_proz, int base_off_level, int survival) {
    const double v = double(level) * (1.0 + double(off_level_proz + survival) / 100.0) + double(base_off_level) + 0.5;
    return std::max(1, static_cast<int>(std::floor(v)));
}

int bronze_level(int level, int off_level_proz, int base_off_level) {
    if (level <= base_off_level) return 1;
    const double v = double(level - base_off_level) / (1.0 + double(off_level_proz) / 100.0);
    return std::max(1, static_cast<int>(std::floor(v + 0.5)));
}

float survival_curve(int minutes) {
    if (minutes < 1) return 0;
    return 100.0f * (1.0f - 1.0f / (1.0f + float(minutes - 1) / 120.0f));
}

int survival_bonus(int minutes) {
    return static_cast<int>(0.1f * survival_curve(minutes));
}

uint32_t death_gold_toll(uint32_t gold, Difficulty d) {
    static const uint32_t n[kDifficulties] = {20, 10, 7, 5, 2};
    return gold / n[int(d)];
}

// ---- Heldenvorlagen ----------------------------------------------------------------------------------------

CharacterSheet sheet_from_template(const HeroTemplate& t, const CreatureRecord& class_record) {
    CharacterSheet s;
    s.hero_class = int(t.stats.hero_class);
    s.level = std::max(1, int(t.stats.level));
    s.experience = t.stats.experience;
    s.gold = t.stats.gold;
    s.stats.level = s.level;
    for (int i = 0; i < kAttributes; ++i) {
        s.stats.base[i] = class_record.base[i];
        s.stats.spent[i] = t.stats.attribute_spent[i];
    }
    for (int i = 0; i < 8; ++i)
        // Nur die Basis: den Anteil der Items (+0x34 der Werte, in den Vorlagen 0) rechnet compute_hero_block aus der
        // Ausrüstung selbst dazu, sonst zählte er bei Heldendateien doppelt.
        if (t.stats.skills[i]) s.skills.push_back({t.stats.skills[i], t.stats.skill_base[i]});
    for (size_t i = 0; i < s.equipment_types.size() && i < t.summary.equipment.size(); ++i)
        s.equipment_types[i] = t.summary.equipment[i];
    for (int slot = 0; slot < 19; ++slot) {
        const uint32_t obj = t.stats.equipment[slot];
        if (!obj) continue;
        for (const HeroItem& it : t.items)
            if (it.object_id == obj) {
                s.equipped.push_back(it.values);
                break;
            }
    }
    return s;
}

HeroInput hero_input(const CharacterSheet& s) {
    HeroInput in;
    in.hero_class = s.hero_class;
    in.stats = s.stats;
    in.skills = s.skills;
    for (const ItemValues& v : s.equipped) in.equipped.push_back(&v);
    return in;
}

}  // namespace sacred::rules
