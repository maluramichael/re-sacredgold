#pragma once
// Gegenstandsvergleich für den Tooltip (Karte 3346, modernes Extra, nie im Original-Modus): ein Gegenstand gegen
// das, was der Held in dem Platz trägt, in den er käme. Reine Regeln ohne Fenster und ohne Spieldaten: Eingabe sind
// die Wertesätze (ItemValues), Ausgabe je Wert beide Seiten, der Unterschied und die Richtung.
//
// Verglichen wird genau, was der Tooltip des Gegenstands zeigt (hud::item_tooltip): Schaden mit den Faktoren des
// Helden (je Art abgeschnitten wie dort), Schutz (Summe der Widerstände, nur ohne Waffen), A, D, Schaden je Art
// (ohne die physische, sie steckt im Schaden) und die Widerstände je Art. Einen Zustand "unbekannt" kennt die Engine
// nicht (alle Werte eines Gegenstands sind sichtbar); die Bonusplätze, die Stufe und die Anforderungen gehören nicht
// zum Vergleich.
//
// Platzwahl (eigene Festlegung): unter den Plätzen, die die Klasse hat und die den Gegenstand nehmen (class_has_slot,
// slot_accepts), gilt der erste, in dem nichts getragen wird (dort gibt es nichts zu vergleichen); sind alle belegt,
// der mit dem kleinsten Wert (CompareItem::worth, bei Gleichstand der mit der kleineren Nummer). Wie bei
// HeroInventory::clear_other_hand zählt, was der Gegenstand noch frei machte: eine zweihändige Waffe rechts nimmt die
// linke Hand mit, ein Gegenstand links die zweihändige Waffe rechts. Der Rechtsklick im Rucksack tauscht dagegen
// mit dem ersten belegten Platz (HeroInventory::slot_for): der Vergleich zeigt den schwächeren, wie die Karte es
// verlangt.
#include <array>
#include <cstdint>
#include <vector>

#include "rules/item_rules.h"

namespace sacred {
struct ItemValues;
}

namespace sacred::rules {

// Ein Gegenstand für den Vergleich: Wertesatz und das, was die Platzwahl braucht. worth ist der Wert des
// Gegenstands (item_worth) und dient nur dazu, den schwächeren von zwei Plätzen zu finden.
struct CompareItem {
    uint32_t type = 0;
    int category = 0;
    int weapon_kind = 0;
    const ItemValues* values = nullptr;
    uint32_t worth = 0;
};

// Was am Helden getragen wird, je Platz (nullptr: leer).
using WornItems = std::array<const CompareItem*, kEquipSlots>;

enum class CompareStat : uint8_t { Damage, Protection, Attack, Defense, DamageKind, Resist };
enum class Verdict : uint8_t { Equal, Better, Worse };

// Ein Wert mit beiden Seiten. min und max sind gleich bei Werten ohne Spanne. diff ist der Unterschied der Mitten
// (neu minus getragen), auf ganze Zahlen weg von null gerundet; die Richtung folgt dem genauen Unterschied.
struct StatDelta {
    CompareStat stat = CompareStat::Damage;
    int kind = 0;  // Art 0..3 bei DamageKind und Resist
    int mine_min = 0, mine_max = 0;
    int worn_min = 0, worn_max = 0;
    int diff = 0;
    Verdict verdict = Verdict::Equal;
};

// Wahl des Platzes: slot -1, wenn die Klasse keinen hat; free, wenn der Gegenstand in einen Platz käme, in dem nichts
// getragen wird und der nichts mitnimmt; replaced die belegten Plätze, die er frei macht (der Platz selbst und eine
// mitgenommene Hand).
struct SlotChoice {
    int slot = -1;
    bool free = false;
    std::vector<int> replaced;
};

struct Comparison {
    bool valid = false;  // es gibt etwas zu vergleichen (sonst leer, siehe choice)
    SlotChoice choice;
    std::vector<StatDelta> stats;  // nur Werte, die auf einer der Seiten nicht 0 sind
};

// Der Platz, in den der Gegenstand käme (siehe oben).
SlotChoice compare_slot(int hero_class, const CompareItem& item, const WornItems& worn);

// Vergleich mit der Platzwahl von compare_slot. damage_factor: Faktoren des Helden je Art (CombatBlock).
Comparison compare_to_worn(int hero_class, const CompareItem& item, const WornItems& worn,
                           const std::array<float, 4>& damage_factor);

// Die Werte zweier Seiten: Summe der Wertesätze von worn (leer: nur Nullen). Für Tests und den Tooltip.
std::vector<StatDelta> compare_values(const CompareItem& item, const std::vector<const CompareItem*>& worn,
                                      const std::array<float, 4>& damage_factor);

// Soll der Vergleich im Tooltip erscheinen? Nur mit der Einstellung und nie im Original-Modus.
bool compare_tooltip_active(bool setting, bool original_mode);

}  // namespace sacred::rules
