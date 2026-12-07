#include "rules/item_sets.h"

#include <cmath>
#include <set>

#include "gamedata/bin_tables.h"

namespace sacred::rules {

SetIndex::SetIndex(const SetsBin& sets) {
    for (const ItemSet& s : sets.sets) {
        if (!s.used) continue;
        pieces_[s.number] = s.piece_count;
        for (uint32_t t : s.items)
            if (t) set_of_type_[t] = s.number;
    }
}

int SetIndex::set_of(uint32_t type) const {
    auto it = set_of_type_.find(type);
    return it == set_of_type_.end() ? 0 : it->second;
}

int SetIndex::piece_count(int set) const {
    auto it = pieces_.find(set);
    return it == pieces_.end() ? 0 : it->second;
}

std::unordered_map<int, int> SetIndex::count_worn(const std::array<uint32_t, 19>& worn,
                                                  const std::vector<uint32_t>& backpack) const {
    std::set<uint32_t> types;
    for (uint32_t t : worn)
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

std::vector<SetBonus> set_bonus_rows(int set) {
    // OpenSacred docs/re/sets.md §3, Beispiele aus items-Auszug: Set 2 und Set 7.
    switch (set) {
        case 2:
            return {{SetBonus::AttributeEndurance, 3, 0, 10, true},
                    {SetBonus::AttributePhysRegen, 3, 0, 10, true},
                    {SetBonus::Skill, 4, 9, 3, true},
                    {SetBonus::Skill, 4, 11, 3, true},
                    {SetBonus::Skill, 5, 10, 2, true}};
        case 7:
            return {{SetBonus::AttackSpeed, 3, 0, 20, true},
                    {SetBonus::Skill, 5, 25, 3, true},
                    {SetBonus::AttackFactor, 5, 0, 0.15f, false}};
        default:
            return {};
    }
}

float set_bonus_value(const SetBonus& b, Difficulty d) {
    const float v = b.value * difficulty_factor(d);
    return b.integer ? std::floor(v) : v;
}

std::vector<SetBonus> active_set_bonuses(int set, int count) {
    std::vector<SetBonus> out;
    for (const SetBonus& b : set_bonus_rows(set))
        if (count >= b.pieces) out.push_back(b);
    return out;
}

}  // namespace sacred::rules
