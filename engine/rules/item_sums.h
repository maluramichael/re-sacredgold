#pragma once
// What the pieces a figure wears add to its values (docs/module-rules.md "Itemboni").
#include <array>
#include <map>
#include <vector>

#include "rules/character.h"
#include "rules/types.h"

namespace sacred::rules {

// Was die Gegenstände einer Figur beitragen (0x5796A0, Schleife über die Ausrüstung).
struct ItemSums {
    ItemEffects effects;
    std::vector<ItemEffect> foe_bonuses;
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
    int spells = 0, weapon_arts = 0;               // 844, 845: levels of every spell, of every combat art
    float day_speed = 1, night_speed = 1;          // 851, 850: speed of the clock by day and by night
    bool animals_are_foes = false;                 // 864
};

ItemSums bonuses_against(const CombatBlock& wearer, const CombatBlock& foe);

// Übergewicht einer Art (0x5711F0): mehr als 7 Stücke, bei denen der physische Schaden (oder Widerstand) die drei
// anderen übertrifft, bei den anderen Arten mehr als 5, geben 15 % auf den Faktor dieses Widerstands.
PerKind dominance_bonus(const std::vector<const ItemValues*>& items);

// a0: Attribute ohne Itemboni (die Skalierung der Boni liest sie). skills nehmen die Stufen der Gegenstände auf.
ItemSums sum_items(const std::vector<const ItemValues*>& items, int hero_class, const std::array<int, kAttributes>& a0,
                   std::vector<SkillSlot>& skills);

}  // namespace sacred::rules
