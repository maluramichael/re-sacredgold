#include "rules/item_sets.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "gamedata/bin_tables.h"

namespace sacred::rules {

SetIndex::SetIndex(const SetsBin& sets) {
    for (const ItemSet& s : sets.sets) {
        if (!s.used) continue;
        std::vector<uint32_t>& list = pieces_[s.number];
        for (uint32_t t : s.items) {
            if (!t) continue;
            set_of_type_[t] = s.number;
            list.push_back(t);
        }
        order_.push_back(s.number);
    }
}

int SetIndex::set_of(uint32_t type) const {
    auto it = set_of_type_.find(type);
    return it == set_of_type_.end() ? 0 : it->second;
}

const std::vector<uint32_t>& SetIndex::pieces(int set) const {
    static const std::vector<uint32_t> none;
    auto it = pieces_.find(set);
    return it == pieces_.end() ? none : it->second;
}

int SetIndex::piece_count(int set) const {
    return int(pieces(set).size());
}

std::unordered_map<int, int> SetIndex::count_worn(const std::array<uint32_t, 19>& worn,
                                                  const std::vector<uint32_t>& backpack,
                                                  const std::vector<uint32_t>& socketed) const {
    std::set<uint32_t> types;
    for (uint32_t t : worn)
        if (t) types.insert(t);
    for (uint32_t t : socketed)
        if (t) types.insert(t);
    // Teile von Set 23 (5101..5106) zählen auch im Rucksack.
    for (uint32_t t : backpack)
        if (t >= 5101 && t <= 5106) types.insert(t);
    std::unordered_map<int, int> n;
    for (uint32_t t : types) {
        const int s = set_of(t);
        if (s) ++n[s];
    }
    return n;
}

namespace {

using F = SetField;
constexpr uint16_t kPh = kPhysical, kFi = kFire, kMa = kMagic, kPo = kPoison;

// clang-format off
// Set, ab Teilen, Feld, Parameter, Ende des Bereichs, c, nur mit vollen Sockeln. a0..a5 sind die Attribute in der
// Reihenfolge von rules::Attribute (a1 Ausdauer, a2 Geschick).
const SetBonus kRows[] = {
    {1, 6, F::ResistFactor, kPo, 0, 0.6f},
    {2, 3, F::Attribute, 1, 0, 10}, {2, 3, F::Attribute, 3, 0, 10},
    {2, 4, F::Skill, 9, 0, 3}, {2, 4, F::Skill, 11, 0, 3}, {2, 5, F::Skill, 10, 0, 2},
    {3, 3, F::Art, 1014, 1016, 2}, {3, 8, F::Luck, 0, 0, 0.2f},
    {4, 2, F::Skill, 5, 0, 4}, {4, 3, F::Skill, 2, 0, 4}, {4, 4, F::Critical, 0, 0, 5},
    {5, 3, F::DamageFactor, kMa, 0, 0.5f}, {5, 5, F::ResistFactor, kFi, 0, 1},
    {6, 3, F::Attribute, 4, 0, 5}, {6, 4, F::Attribute, 3, 0, 5}, {6, 5, F::Attribute, 0, 0, 10},
    {6, 5, F::Attribute, 2, 0, 10}, {6, 5, F::Attribute, 3, 0, 10}, {6, 8, F::Art, 15, 15, 2},
    {6, 8, F::Art, 18, 18, 2}, {6, 8, F::Art, 20, 20, 2}, {6, 8, F::Art, 22, 22, 2}, {6, 9, F::Art, 13, 13, 2},
    {6, 9, F::Art, 17, 17, 2}, {6, 9, F::Art, 19, 19, 2}, {6, 9, F::Art, 21, 21, 2}, {6, 9, F::Art, 1019, 1019, 2},
    {7, 3, F::AttackSpeed, 0, 0, 20}, {7, 5, F::Skill, 25, 0, 3}, {7, 5, F::AttackFactor, 0, 0, 0.15f},
    {7, 7, F::Critical, 0, 0, 10},
    {8, 3, F::Attribute, 0, 0, 10}, {8, 3, F::Attribute, 1, 0, 8}, {8, 5, F::Skill, 4, 0, 3},
    {9, 4, F::Skill, 2, 0, 3}, {9, 4, F::Skill, 9, 0, 3}, {9, 4, F::Skill, 10, 0, 3}, {9, 7, F::Luck, 0, 0, 0.2f},
    {10, 3, F::Skill, 7, 0, 3}, {10, 3, F::Attribute, 2, 0, 10}, {10, 5, F::Art, 1004, 1008, 2},
    {11, 3, F::Skill, 2, 0, 3}, {11, 3, F::Skill, 3, 0, 3}, {11, 5, F::Attribute, 0, 0, 20},
    {11, 5, F::Attribute, 1, 0, 10},
    {12, 2, F::Skill, 14, 0, 3}, {12, 4, F::Skill, 19, 0, 2}, {12, 4, F::Attribute, 4, 0, 10},
    {13, 3, F::Attribute, 2, 0, 15}, {13, 5, F::Skill, 26, 0, 2}, {13, 5, F::Skill, 27, 0, 2},
    {13, 7, F::Art, 1049, 1053, 2},
    {14, 3, F::Attribute, 2, 0, 10}, {14, 4, F::Attribute, 0, 0, 10}, {14, 5, F::Skill, 25, 0, 3},
    {14, 6, F::Skill, 2, 0, 3},
    {15, 3, F::Attribute, 1, 0, 10}, {15, 3, F::Attribute, 2, 0, 10}, {15, 5, F::Skill, 8, 0, 2},
    {15, 5, F::Skill, 27, 0, 2},
    {16, 3, F::Skill, 12, 0, 3}, {16, 3, F::Skill, 14, 0, 3}, {16, 5, F::ResistFactor, kPh, 0, 0.15f},
    {17, 2, F::Skill, 2, 0, 4}, {17, 2, F::Skill, 4, 0, 4}, {17, 4, F::AttackSpeed, 0, 0, 30},
    {18, 3, F::Attribute, 0, 0, 10}, {18, 5, F::Skill, 2, 0, 3}, {18, 5, F::Skill, 3, 0, 3},
    {18, 7, F::Skill, 11, 0, 3},
    {19, 5, F::AllArts, 0, 0, 2}, {19, 5, F::Experience, 0, 0, 0.1f},
    {20, 3, F::Skill, 9, 0, 3}, {20, 3, F::Skill, 11, 0, 3}, {20, 4, F::Critical, 0, 0, 10},
    {20, 7, F::AttackFactor, 0, 0, 0.3f}, {20, 7, F::DefenseFactor, 0, 0, 0.3f},
    {21, 3, F::Skill, 9, 0, 3}, {21, 3, F::Skill, 20, 0, 3},
    {22, 3, F::Resist, kFi, 0, 30}, {22, 5, F::WeaponFactor, kFi, 0, 1}, {22, 5, F::ResistFactor, kFi, 0, 1},
    {24, 3, F::SpellFactor, 0, 0, 0.3f}, {24, 5, F::StrengthDamage, 0, 0, 40}, {24, 6, F::SpellRegen, 0, 0, 0.2f},
    {24, 6, F::Art, 13, 13, 10},
    {25, 3, F::SpellFactor, 0, 0, 0.2f}, {25, 4, F::SpellRegen, 0, 0, 0.1f}, {25, 4, F::Art, 17, 17, 10},
    {26, 3, F::Skill, 2, 0, 5}, {26, 4, F::DefenseFactor, 0, 0, 0.3f}, {26, 5, F::DamageFactor, kPo, 0, 0.4f},
    {27, 3, F::Art, 1049, 1049, 6}, {27, 4, F::DamageFactor, kFi, 0, 0.5f}, {27, 5, F::Critical, 0, 0, 5},
    {28, 3, F::Skill, 9, 0, 7}, {28, 5, F::DamageFactor, kPo, 0, 0.4f},
    {29, 2, F::Skill, 7, 0, 8}, {29, 4, F::DamageFactor, kFi, 0, 0.5f}, {29, 5, F::Critical, 0, 0, 6},
    {30, 2, F::Skill, 21, 0, 10}, {30, 3, F::Art, 25, 25, 4}, {30, 4, F::DamageFactor, kMa, 0, 0.25f},
    {31, 2, F::Skill, 17, 0, 6}, {31, 3, F::Skill, 15, 0, 6}, {31, 4, F::DamageFactor, kFi, 0, 0.3f},
    {32, 3, F::Skill, 16, 0, 6}, {32, 4, F::Skill, 18, 0, 6}, {32, 5, F::DamageFactor, kMa, 0, 0.4f},
    {33, 3, F::Equalize}, {34, 3, F::Equalize}, {35, 3, F::Equalize}, {36, 3, F::Equalize}, {37, 3, F::Equalize},
    {38, 5, F::Equalize},
    {39, 2, F::Skill, 14, 0, 5}, {39, 4, F::Attribute, 4, 0, 10},
    {40, 6, F::HealthPercent, 0, 0, 4},
    {41, 2, F::Skill, 22, 0, 5}, {41, 5, F::MagicDefence, 0, 0, 15},
    {42, 2, F::Skill, 28, 0, 5}, {42, 4, F::Art, 1030, 1037, 3},
    {43, 2, F::Skill, 2, 0, 5},
    {44, 2, F::Skill, 5, 0, 5}, {44, 3, F::MagicDefence, 0, 0, 10}, {44, 4, F::Critical, 0, 0, 9},
    {45, 2, F::DefenseFactor, 0, 0, 0.3f}, {45, 3, F::Attribute, 4, 0, 10},
    {46, 2, F::Skill, 2, 0, 5}, {46, 3, F::Attribute, 0, 0, 10},
    {47, 2, F::Skill, 26, 0, 5}, {47, 3, F::Attribute, 3, 0, 10}, {47, 4, F::AllArts, 0, 0, 3},
    {48, 2, F::Skill, 2, 0, 5}, {48, 3, F::Attribute, 2, 0, 10},
    {49, 2, F::Skill, 2, 0, 5}, {49, 3, F::Attribute, 0, 0, 10},
    {50, 2, F::Skill, 5, 0, 5}, {50, 3, F::Art, 1083, 1084, 2}, {50, 4, F::Critical, 0, 0, 15},
    {51, 2, F::Skill, 2, 0, 5}, {51, 3, F::AttackFactor, 0, 0, 0.15f}, {51, 4, F::PaceFactor, 0, 0, 1.15f},
    {52, 2, F::Skill, 31, 0, 5}, {52, 3, F::Attribute, 3, 0, 10},
    {53, 2, F::Skill, 33, 0, 5}, {53, 3, F::Art, 55, 55, 3}, {53, 7, F::Luck, 0, 0, 0.2f},
    {54, 2, F::Skill, 11, 0, 5}, {54, 3, F::Attribute, 2, 0, 10}, {54, 6, F::ResistFactor, kPo, 0, 0.25f},
    {55, 2, F::Skill, 2, 0, 3}, {55, 3, F::Skill, 25, 0, 5}, {55, 4, F::AttackFactor, 0, 0, 0.15f},
    {55, 6, F::Attribute, 0, 0, 10},
    {56, 2, F::Skill, 25, 0, 5}, {56, 4, F::Attribute, 3, 0, 10}, {56, 5, F::Critical, 0, 0, 9},
    {56, 6, F::ResistFactor, kPo, 0, 0.25f},
    {57, 2, F::Skill, 11, 0, 5}, {57, 3, F::DefenseFactor, 0, 0, 0.15f}, {57, 4, F::Attribute, 1, 0, 10},
    {58, 2, F::Skill, 32, 0, 5}, {58, 3, F::Skill, 25, 0, 5}, {58, 4, F::Attribute, 2, 0, 10},
    {59, 2, F::Skill, 14, 0, 5}, {59, 3, F::MagicDefence, 0, 0, 15}, {59, 4, F::Attribute, 4, 0, 10},
    {60, 2, F::Skill, 4, 0, 5},
    {61, 2, F::Skill, 5, 0, 5}, {61, 3, F::Critical, 0, 0, 6},
    {62, 2, F::Attribute, 2, 0, 6}, {62, 3, F::WeaponFactor, kPh, 0, 0.15f},
    {63, 2, F::Skill, 7, 0, 5}, {63, 3, F::Critical, 0, 0, 6}, {63, 4, F::AttackSpeed, 0, 0, 10, true},
    {64, 2, F::Skill, 3, 0, 5},
    {65, 2, F::Skill, 14, 0, 5}, {65, 3, F::MagicDefence, 0, 0, 10}, {65, 4, F::SpellFactor, 0, 0, 0.15f}, {65, 4, F::SpellRegen, 0, 0, 0.15f, true},
};
// clang-format on

bool whole(SetField f) {
    return f == F::Attribute || f == F::Skill || f == F::Art || f == F::AllArts || f == F::AttackSpeed ||
           f == F::Resist || f == F::StrengthDamage;
}

}  // namespace

std::vector<SetBonus> set_bonus_rows(int set) {
    std::vector<SetBonus> out;
    for (const SetBonus& b : kRows)
        if (b.set == set) out.push_back(b);
    return out;
}

float set_bonus_value(const SetBonus& b, Difficulty d) {
    if (b.field == F::HealthPercent || b.field == F::Equalize) return b.c;
    const float v = b.c * difficulty_factor(d);
    return whole(b.field) ? std::floor(v) : v;
}

std::vector<SetBonus> active_set_bonuses(int set, int count, bool sockets_full) {
    std::vector<SetBonus> out;
    for (const SetBonus& b : set_bonus_rows(set))
        if (count >= b.pieces && (!b.sockets || sockets_full)) out.push_back(b);
    return out;
}

SetSums set_sums(const std::unordered_map<int, int>& counts, Difficulty d, const std::vector<int>& full) {
    SetSums s;
    const auto wears = [&](int set, int pieces) {
        const auto it = counts.find(set);
        return it != counts.end() && it->second >= pieces;
    };
    // 0x535183, 0x535261: one draw per group, even when both sets qualify.
    if (wears(61, 4)) {
        s.exorcism = 0.15f * difficulty_factor(d);
        if (std::find(full.begin(), full.end(), 61) != full.end()) s.fireball_chance = int(15 * difficulty_factor(d));
    }
    if (wears(54, 7)) s.exorcism += 0.3f * difficulty_factor(d);
    if (wears(31, 5) || wears(60, 3)) s.wound_ten = int(10 * difficulty_factor(d));
    if (wears(40, 2) || wears(48, 4)) s.wound_six = int(6 * difficulty_factor(d));
    for (const SetBonus& b : kRows) {
        if (!wears(b.set, b.pieces)) continue;
        if (b.sockets && std::find(full.begin(), full.end(), int(b.set)) == full.end()) continue;
        const float v = set_bonus_value(b, d);
        const size_t p = b.param < kDamageKinds ? b.param : 0;
        switch (b.field) {
            case F::Attribute:
                s.attributes[b.param] += int(v);
                break;
            case F::Skill:
                s.skills.push_back({b.param, int(v)});
                break;
            case F::Art:
                for (int a = b.param; a <= b.last; ++a) s.arts[a] += int(v);
                break;
            case F::AllArts:
                s.all_arts += int(v);
                break;
            case F::AttackSpeed:
                s.attack_speed += int(v);
                break;
            case F::PaceFactor:
                s.pace_factor = v;
                break;
            case F::AttackFactor:
                s.attack += v;
                break;
            case F::DefenseFactor:
                s.defense += v;
                break;
            case F::DamageFactor:
                s.damage[p] += v;
                break;
            case F::WeaponFactor:
                s.weapon[p] += v;
                break;
            case F::SpellFactor:
                s.spell += v;
                break;
            case F::ResistFactor:
                s.resist_factor[p] += v;
                break;
            case F::Resist:
                s.resist[p] += v;
                break;
            case F::SpellRegen:
                s.spell_regen += v;
                break;
            case F::HealthPercent:
                s.health_percent += v;
                break;
            case F::StrengthDamage:
                s.strength_damage += int(v);
                break;
            case F::Equalize:
                s.equalize = true;
                break;
            case F::Critical:
                s.critical += v;
                break;
            case F::MagicDefence:
                s.magic_defence += v;
                break;
            case F::Luck:
                // Jedes Set rechnet einzeln: l = floor(l (1 + 0,2 D) + 0,5); hier die Faktoren nacheinander.
                s.luck = (1.0f + s.luck) * (1.0f + v) - 1.0f;
                break;
            case F::Experience:
                s.experience += v;
                break;
        }
    }
    return s;
}

}  // namespace sacred::rules
