#pragma once
// Rudel eines FillSector-Laufs (selbst gelesen, 0x47D755..0x47DD6B): wer anführt und wie viele Plätze sein Rudel
// hat. Ein Lauf stellt nur seinen ersten Anführer auf, jeden weiteren lässt er fallen (0x47DEE5: er verlangt 2.000
// Zellen Abstand, die es in einem Sektor nicht gibt). Ohne Windows-Header.
#include <cstdint>
#include <functional>
#include <vector>

namespace sacred {
struct GameData;
}

namespace sacred::game {

// Die drei Zähler eines Laufs: wie viele Kreaturen ihrer Art noch folgen, bis wieder eine anführt.
struct PackCounters {
    int bands = 0;   // Klassen 9 und 14 und ihre Typen (Diebe, Wachen der Fürsten)
    int tribes = 0;  // Goblinkrieger, Dunkel- und Eiselfen
    int wolves = 0;
};

// Plätze im Rudel, wenn diese Kreatur eines anführt, sonst 0. creature_class: Klasse aus Creature.pak (0x43ADC0),
// rand: rand() des Laufs. In Verliesen (dungeon) sind es halb so viele Plätze, auch im Zähler (0x47DD6B).
int pack_slots(PackCounters& counters, int32_t type, int creature_class, const std::function<int32_t()>& rand,
               bool dungeon = false);

// Dichte eines Laufs je Gebietsfläche (0x47CDF5..0x47CECF, Wahl bei 0x47D3D4): die Werte a und b des Datensatzes,
// um die Dichte d des Sektors in Prozent geändert (bei a = b zählt für den größeren bzw. kleineren der beiden nur
// d / 2), ganzzahlig. Ein Held höchstens auf der niedrigsten Stufe des Sektors bekommt den unteren Wert, ab der
// höchsten den oberen, dazwischen würfelt rand.
int fill_density(int a, int b, int d, int hero_level, int lowest, int highest, const std::function<int32_t()>& rand);

// ---- Gegenstände einer Füllkreatur (0x47F8E0, Aufruf je Kreatur bei 0x47D625; docs/module-combat.md) ----

// Was der Macher von der Welt braucht.
struct ItemMaker {
    std::function<int32_t()> rand;
    std::function<bool(int)> motion;  // hat das Modell der Kreatur den Bewegungsplatz (0x4117B0)?
    // Typwahl 0x5C7FA0 auf der Stufe des Laufs, Kategorie 5 Waffen oder 13 Schilde, Waffenart oder -1; 0 keiner.
    std::function<uint32_t(int category, int weapon_kind)> pick;
    std::function<int(uint32_t)> weapon_kind;  // Weapon.pak +0x1E, -1 ohne Satz
    std::function<uint32_t(uint32_t)> worn;    // getragenes Stück für diese Kreatur (armour_switch), 0 nichts
};

// Nach der ersten MakeGroup-Regel, die den Typ nennt (0x47FA86..0x47FC15): je Platz rand() % 100 unter der Chance,
// dann ein Eintrag des Pools (bei nur einem ohne Wurf). Ergebnis in der Reihenfolge, in der der Kreaturenmacher
// anlegt: Waffe, zweiter Gegenstand, getragenes Stück.
std::vector<int32_t> rule_items(int32_t type, const int32_t (&pool)[3], const int32_t (&chance)[3],
                                const std::vector<std::vector<uint32_t>>& pools, const ItemMaker& maker);

// Für Typen ohne Regel (0x47FD72..0x480547): Waffenart nach den Bewegungen des Modells, ein Schild zur einhändigen
// Waffe und ein getragenes Stück aus der Liste des Typs. below_hero: die Stufe des Laufs liegt unter der des Helden.
std::vector<int32_t> general_items(int32_t type, bool below_hero, const ItemMaker& maker);

// Rüstungswechsel (0x43CA20, Listen aus Rust.bin): was eine Kreatur dieses Typs statt item trägt, 0 nichts.
uint32_t armour_switch(const GameData& data, int32_t creature_type, uint32_t item);

}  // namespace sacred::game
