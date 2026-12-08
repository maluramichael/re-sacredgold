#pragma once
// Die Werkbank des Schmieds (docs/module-smith.md): ein Gegenstand im Raster 3 x 5, bis zu vier Teile, die auf
// die Sockel warten, und das Upgrade am Zeiger. Die Griffe des Fensters (0x6A4380) als Funktionen auf dem Helden,
// ohne Oberfläche. Regeln und Preise in rules/smith.h.
//
// Gegenstände auf der Werkbank sind nicht im Inventar des Helden; put_back bringt sie zurück (Fenster zu, vor dem
// Speichern). Was dort keinen Platz findet, gibt die Funktion zurück: es gehört zu Füßen des Schmieds.
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "game/hero_character.h"
#include "rules/smith.h"

namespace sacred::game {

constexpr int kBenchWidth = 3, kBenchHeight = 5;

struct SmithBench {
    bool dwarf = false;  // der Zwerg schmiedet selbst (Fertigkeit 33)
    int tier = 0;        // Stufe des Schmieds 0..5
    std::optional<InventoryItem> work;
    int work_x = 0, work_y = 0;  // obere linke Zelle im Raster
    std::array<std::optional<InventoryItem>, rules::kSmithSockets> waiting;
    uint32_t upgrade = 0;  // Upgrade am Zeiger: nur sein Typ (Zeigerart 5), 0 keins

    // Sockel, die das Fenster zeigt (höchstens vier), und wie viele davon gefüllt sind.
    int sockets() const;
    int filled() const;
    bool anything_waits() const;
};

// Wert der Fertigkeit 33 mit den Anteilen der Gegenstände (0x582450), 0 ohne.
int smithing_skill(const HeroCharacter& hero);

// Darf geschmiedet werden: beim Zwerg Gegenstand und wartende Teile nicht über seiner Stufe (0x6A2DF0).
bool smith_allows(const HeroCharacter& hero, const SmithBench& b);
// Preis der Arbeit, 0 ohne Gegenstand (0x6A2B20).
uint32_t smith_price(const HeroCharacter& hero, const SmithBench& b);
bool smith_can_work(const HeroCharacter& hero, const SmithBench& b);
// Der Arbeitsknopf (0x6A2660): Gold weg, jedes wartende Teil der Reihe nach in den nächsten Sockel.
bool smith_work(HeroCharacter& hero, SmithBench& b);

struct SmithPress {
    bool done = false;                    // der Griff hat etwas bewegt
    std::vector<InventoryItem> leftover;  // ohne Platz im Rucksack: zu Füßen des Schmieds
};
// Klick ins Raster mit der Zelle unter dem Zeiger: Gegenstand am Zeiger hinein (tauschen) oder herausnehmen.
SmithPress smith_press_grid(HeroCharacter& hero, SmithBench& b, int cell_x, int cell_y);
// Klick auf den Sockel i: leer: Teil am Zeiger wartet dort bzw. kommt zurück; gefüllt: mit leerem Zeiger alle
// Sockel leeren, das Teil dieses Sockels an den Zeiger (ein Upgrade ist verloren).
SmithPress smith_press_socket(HeroCharacter& hero, SmithBench& b, int i);
// Knopf 0..2: das Upgrade dieser Art an den Zeiger, wenn dort nichts oder ein Upgrade hängt.
bool smith_press_button(const HeroCharacter& hero, SmithBench& b, int button);

// Fenster zu: Gegenstand und wartende Teile in den Rucksack (Upgrades verfallen), Zeiger ohne Upgrade. Gibt zurück,
// was keinen Platz fand.
std::vector<InventoryItem> smith_put_back(HeroCharacter& hero, SmithBench& b);

}  // namespace sacred::game
