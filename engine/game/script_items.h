#pragma once
// Zustand der Skriptbefehle um Gegenstände und Belohnungen (script_ops_items.cpp, docs/module-script.md
// "Gegenstände, Belohnungen und Karte"): Zähler von SetOnKill und SetOnCollect, Beute von SetDrop, Kartenzeichen und
// die von SetCV gesetzten Grundwerte. Im Spielstand als Abschnitt ITEM (interact/interact_save.cpp). Ohne
// Windows-Header.
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace sacred::game {

// Eintrag der Listen +0x7614 (Töten) und +0x7620 (Aufheben), je Typ höchstens einer.
struct CountEntry {
    int32_t type = 0;
    int32_t left = 0, asked = 0;
    std::string function;
};

// Eintrag der Liste +0x762C.
struct ScriptDrop {
    int32_t creature = 0, item = 0, chance = 0;
};

// SetMapIcon (97), für die Weltkarte: mit Text ein Ortsname (a Krümmung, b Winkel), ohne ein Ort der Lupe (a Art).
struct MapIcon {
    int32_t x = 0, y = 0, a = 0, b = 0;
    std::string text;
};

struct ItemScripts {
    std::vector<CountEntry> on_kill, on_collect;
    std::vector<ScriptDrop> drops;
    std::vector<MapIcon> map_icons;
    std::map<uint32_t, std::array<int16_t, 6>> base_values;  // Kreatur -> Grundwerte, -1 unverändert
};

// Meldung eines Zählschritts für die Anzeige.
struct CountNotice {
    int32_t type = 0;
    int done = 0, asked = 0;
    bool item = false;
    std::string text;  // key of a ready line, without a count
};

}  // namespace sacred::game
