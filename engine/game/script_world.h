#pragma once
// Weltzustand der Skriptbefehle für Pools und Regionen (docs/module-script.md "Regionen"): was SetRG, RegionFrei,
// ReplaceSpawn und RegionChange hinterlassen. Steht mit den Pools des Interpreters im Spielstandabschnitt SWLD, der
// in älteren Ständen fehlt (dann bleibt, was das Startskript gebaut hat). Ohne Windows-Header.
#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "script/interpreter.h"

namespace sacred::game {

class SaveReader;
class SaveWriter;

// SetRG (37): Rechteck in Zellen mit Namen ("RES:1": ein Acker), gespeichert wie die Tabelle am Skriptmanager +0x348.
struct ScriptRect {
    int32_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    std::string name;
};

// ReplaceSpawn (96, 0x4A79D0): ersetzt in späteren Füllungen eines Gebiets oder Sektors die Typen der Zeilen.
struct SpawnReplacement {
    struct Line {
        int32_t type = 0, weight = -1, hostile = -1;  // -1: die Zeile der Füllung behält ihren Wert
    };
    int32_t sx = -1, sy = -1, area = -1;
    std::vector<int32_t> from;
    std::vector<Line> to;  // je Platz von from
    uint32_t flags = 0;    // Flagwort des Laufs
    int32_t side = 0;      // 1 feindlich, 0 friedlich
};

struct ScriptWorld {
    std::vector<ScriptRect> rects;
    std::set<int32_t> pacified;  // RegionFrei (124): Nummern der befriedeten Gebiete
    std::vector<SpawnReplacement> replacements;
    std::set<uint32_t> keep_type;  // Kreaturen mit CreateNPC 6B über 0: RegionChange lässt sie (+0x2B7 Bit 8)
    std::set<int32_t> hero_qbits;  // Questbits des Helden (HeroQBit): Schwierigkeit * 160 + Bit, im Spielstand am Ende
};

void write_script_world(SaveWriter& w, const ScriptWorld& s, const std::vector<script::Interpreter::PoolEntry>& pools);
void read_script_world(SaveReader& r, ScriptWorld& s, std::vector<script::Interpreter::PoolEntry>& pools);

}  // namespace sacred::game
