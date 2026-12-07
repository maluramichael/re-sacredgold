#pragma once
// Rudel eines FillSector-Laufs (selbst gelesen, 0x47D755..0x47DD6B): wer anführt und wie viele Plätze sein Rudel
// hat. Ein Lauf stellt nur seinen ersten Anführer auf, jeden weiteren lässt er fallen (0x47DEE5: er verlangt 2.000
// Zellen Abstand, die es in einem Sektor nicht gibt). Ohne Windows-Header.
#include <cstdint>
#include <functional>

namespace sacred::game {

// Die drei Zähler eines Laufs: wie viele Kreaturen ihrer Art noch folgen, bis wieder eine anführt.
struct PackCounters {
    int bands = 0;   // Klassen 9 und 14 und ihre Typen (Diebe, Wachen der Fürsten)
    int tribes = 0;  // Goblinkrieger, Dunkel- und Eiselfen
    int wolves = 0;
};

// Plätze im Rudel, wenn diese Kreatur eines anführt, sonst 0. creature_class: Klasse aus Creature.pak (0x43ADC0),
// rand: rand() des Laufs. In Verliesen halbiert das Original die Plätze (nicht nachgebaut).
int pack_slots(PackCounters& counters, int32_t type, int creature_class, const std::function<int32_t()>& rand);

}  // namespace sacred::game
