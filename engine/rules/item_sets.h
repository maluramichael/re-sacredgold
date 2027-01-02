#pragma once
// Sets: Zuordnung Teil -> Set aus sets.bin (der Lader 0x42C3E0 schreibt die Setnummer nach Weapon.pak +0x23),
// Zählung getragener Teile (0x5711F0) und Setboni. Die Boni stehen nicht in sets.bin, sondern als Verzweigung
// über die Sets 1..65 in der Exe (0x571710, Sprungtabelle 0x578DC0, dazu die Leser der Zählung an anderen
// Stellen); die Zahlen hier nach OpenSacred docs/re/sets.md §3 und §4. Was fehlt, steht in docs/module-rules.md
// "Sets".
#include <array>
#include <cstdint>
#include <map>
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
    // Teile eines Sets in der Reihenfolge von sets.bin; leer, wenn es das Set nicht gibt.
    const std::vector<uint32_t>& pieces(int set) const;
    // Setnummern in der Reihenfolge von sets.bin.
    const std::vector<int>& sets() const { return order_; }

    // Getragene Teile je Set: verschiedene Typen über die 19 Plätze und die gesockelten Gegenstände (und, für Set 23,
    // den Rucksack).
    std::unordered_map<int, int> count_worn(const std::array<uint32_t, 19>& worn,
                                            const std::vector<uint32_t>& backpack = {},
                                            const std::vector<uint32_t>& socketed = {}) const;

private:
    std::unordered_map<uint32_t, int> set_of_type_;
    std::unordered_map<int, std::vector<uint32_t>> pieces_;
    std::vector<int> order_;
};

// Worauf eine Zeile wirkt. D ist der Faktor der Schwierigkeit (0x51CEF0), c der Wert der Zeile.
enum class SetField : uint8_t {
    Attribute,       // param 0..5 (a0..a5, rules::Attribute); floor(c D)
    Skill,           // param Fertigkeit; floor(c D), nur auf einen belegten Platz
    Art,             // Künste param..last: Bonusstufen floor(c D)
    AllArts,         // jede Kunst des Helden: floor(c D)
    AttackSpeed,     // floor(c D)
    PaceFactor,      // Gang = floor(Gang c D) (Set 51)
    AttackFactor,    // c D auf den Faktor von A (+0xE6)
    DefenseFactor,   // c D auf den Faktor von D (+0xEA)
    DamageFactor,    // c D, Art param, Waffen und Zauber (m, +0x96)
    WeaponFactor,    // c D, Art param, nur Waffen (m', +0xA6)
    SpellFactor,     // c D, alle vier Arten, nur Zauber (n, +0xB6)
    ResistFactor,    // c D auf den Faktor des Widerstands der Art param (+0xD6)
    Resist,          // floor(c D) Widerstand der Art param
    SpellRegen,      // c D auf die Regeneration der Zauber (+0xEE)
    HealthPercent,   // höchstes Leben + c %, ohne D (Set 40, 0x565B51)
    StrengthDamage,  // physisch min und max + floor(a0 floor(c D) / 100) (Set 24)
    Equalize,        // Sets 33..38: alle Schäden floor(a0/2)..a0, alle Widerstände a1, ersetzt die der Items
    Critical,        // + c D zur Wirkung 859 (kritischer Treffer, 0x56E8CC)
    MagicDefence,    // + c D to effect 858 (0x561860)
    Luck,            // Glück (Wirkung 840) mal (1 + c D) (0x564A60)
    Experience       // Erfahrung für Tötungen mal (1 + c D) (0x57DDE3)
};

// Eine Zeile der Setboni: gilt ab "pieces" getragenen Teilen.
// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding): Reihenfolge der Exe
struct SetBonus {
    uint8_t set = 0;
    uint8_t pieces = 0;
    SetField field = SetField::Attribute;
    uint16_t param = 0, last = 0;  // last: Ende eines Bereichs von Künsten
    float c = 0;
    bool sockets = false;  // Sets 60..65: nur mit drei Teilen desselben Sets in den Sockeln eines seiner Teile
};
std::vector<SetBonus> set_bonus_rows(int set);
// Wert einer Zeile auf einer Schwierigkeit: ganze Zahlen floor(c D), Faktoren c D, HealthPercent c.
float set_bonus_value(const SetBonus& b, Difficulty d);
// Zeilen, die bei count Teilen gelten; sockets_full: die Bedingung der Sets 60..65 ist erfüllt.
std::vector<SetBonus> active_set_bonuses(int set, int count, bool sockets_full = false);

// Alles, was die getragenen Sets dem Helden geben.
struct SetSums {
    std::array<int, kAttributes> attributes{};
    std::vector<std::pair<int, int>> skills;  // (Fertigkeit, Stufen)
    std::map<int, int> arts;                  // Kunst -> Bonusstufen
    int all_arts = 0;
    int attack_speed = 0;
    float pace_factor = 0;  // 0: keiner
    float attack = 0, defense = 0;
    PerKind damage{}, weapon{}, resist_factor{}, resist{};
    float spell = 0;
    float spell_regen = 0;  // Anteil
    float health_percent = 0;
    int strength_damage = 0;  // Prozent der Stärke
    bool equalize = false;
    float critical = 0;
    int wound_ten = 0, wound_six = 0, fireball_chance = 0;
    float exorcism = 0;
    float magic_defence = 0;
    float luck = 0, experience = 0;  // Faktor 1 + x
};
// counts: Teile je Set (count_worn); full: Sets, deren Sockelbedingung erfüllt ist. Reihenfolge Set 1 aufwärts.
SetSums set_sums(const std::unordered_map<int, int>& counts, Difficulty d, const std::vector<int>& full = {});

}  // namespace sacred::rules
