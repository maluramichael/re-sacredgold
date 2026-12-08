#pragma once
// Rudel eines FillSector-Laufs (selbst gelesen, 0x47D755..0x47DD6B): wer anführt und wie viele Plätze sein Rudel
// hat. Ein Lauf stellt nur seinen ersten Anführer auf, jeden weiteren lässt er fallen (0x47DEE5: er verlangt 2.000
// Zellen Abstand, die es in einem Sektor nicht gibt). Ohne Windows-Header.
#include <cstdint>
#include <functional>
#include <vector>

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

// Gegenstände einer Füllkreatur nach ihrer MakeGroup-Regel (0x47F8E0, Würfe 0x47FA86..0x47FC0A): je Platz
// rand() % 100 unter der Chance, dann ein Eintrag des Waffenpools (bei nur einem ohne Wurf). Den zweiten gibt es nur
// nach einem ersten, zu dem takes_second ja sagt.
// ponytail: der dritte Platz (Rüstung über die Tabelle aus Rust.bin), die eigenen Listen der Oger, Trolle und
// Wachen (0x4805E0..0x480787) und der allgemeine Macher für Typen ohne Regel fehlen.
std::vector<int32_t> rule_items(const int32_t (&pool)[3], const int32_t (&chance)[3],
                                const std::vector<std::vector<uint32_t>>& pools,
                                const std::function<bool(uint32_t)>& takes_second,
                                const std::function<int32_t()>& rand);

}  // namespace sacred::game
