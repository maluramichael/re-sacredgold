#pragma once
// Sets: Zuordnung Teil -> Set aus sets.bin (der Lader 0x42C3E0 schreibt die Setnummer nach Weapon.pak +0x23),
// Zählung getragener Teile (0x5711F0) und Setboni. Die Boni stehen nicht in sets.bin, sondern als Verzweigung
// über die Sets 1..65 in der Exe (0x571710, Sprungtabelle 0x578DC0, OpenSacred docs/re/sets.md §3); hier nur die
// dort ausgeschriebenen Beispielzeilen, der Rest ist offen (docs/module-rules.md "Sets").
#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "rules/types.h"

namespace sacred {
struct SetsBin;
}

namespace sacred::rules {

class SetIndex {
public:
    SetIndex() = default;
    explicit SetIndex(const SetsBin& sets);
    // Setnummer eines Item-Typs, 0 wenn keiner.
    int set_of(uint32_t type) const;
    int piece_count(int set) const;  // Teile laut sets.bin
    size_t size() const { return set_of_type_.size(); }

    // Getragene Teile je Set: verschiedene Typen über die 19 Plätze (und, für Set 23, den Rucksack).
    std::unordered_map<int, int> count_worn(const std::array<uint32_t, 19>& worn,
                                            const std::vector<uint32_t>& backpack = {}) const;

private:
    std::unordered_map<uint32_t, int> set_of_type_;
    std::unordered_map<int, int> pieces_;
};

// Eine Zeile der Setboni: gilt ab "pieces" getragenen Teilen. Ganzzahlen floor(c D), Gleitwerte c D mit dem
// Faktor D der Schwierigkeit (0x51CEF0).
struct SetBonus {
    enum Field { AttributeEndurance, AttributePhysRegen, Skill, AttackSpeed, AttackFactor } field;
    int pieces = 0;
    int skill = 0;     // bei Field::Skill
    float value = 0;   // c
    bool integer = true;
};
std::vector<SetBonus> set_bonus_rows(int set);
// Wert einer Zeile auf einer Schwierigkeit.
float set_bonus_value(const SetBonus& b, Difficulty d);
// Zeilen, die bei count Teilen gelten.
std::vector<SetBonus> active_set_bonuses(int set, int count);

}  // namespace sacred::rules
