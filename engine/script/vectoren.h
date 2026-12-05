#pragma once
// Vectoren.bin: das Inhaltsverzeichnis eines Skriptverzeichnisses, drei gezählte Tabellen bis zum Dateiende.
// Herkunft: OpenSacred docs/02-data-formats.md §7.1 (Lader 0x46FBxx-0x47021E) und docs/re/netscript.md "Quests"
// (Funktionstabelle 0xAAB708, Questvektor 0xAABF18). Belegt am 05.12.2026 an allen 20 Dateien: Rest 0, die
// Funktionsblöcke liegen lückenlos ab 0 und decken FunkCode.bin genau ab (tests/test_script.cpp).
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace sacred::script {

// Eintrag der Funktionstabelle, 84 Byte: Name[64], Stelle, Länge, Quest, Region, 0.
struct FunctionBlock {
    std::string name;
    int32_t offset = 0;   // Stelle in FunkCode.bin
    int32_t length = 0;
    int32_t quest = -1;   // -1 oder Kennung einer Quest der Tabelle 2 (belegt: jede kommt dort vor)
    int32_t region = 0;   // 0, 1..23 in den Ancaria-Kampagnen; Belohnung:/Strafe:-Funktionen: Wert mit Bit 31 (Bedeutung offen)
    int32_t reserved = 0; // in den Dateien immer 0; im Original +0x50 "erledigt"
};

// Eintrag der Questtabelle, 292 Byte: Kennung, Name[64], 192 Nullbytes, acht i32.
// values[2..6] sind Funktionsindizes der Abschnitte QIS_Trigger, QIS_OnEnter, QIS_OnSetUp, QIS_OnExit, QIS_OnLose
// (0 = keiner; belegt 05.12.2026 durch Abgleich mit der Namenssuche, im Original +0x10C..+0x11C).
// values[0] (meist 15 oder 0), values[1] und values[7] (im Original +0x120 die Laufzeitflags, hier 0) sind offen.
struct QuestEntry {
    uint32_t id = 0;
    std::string name;
    bool zero_ok = true;   // die 192 Bytes sind 0
    int32_t values[8] = {};

    int32_t trigger_fn() const { return values[2]; }
    int32_t on_enter_fn() const { return values[3]; }
    int32_t on_setup_fn() const { return values[4]; }
    int32_t on_exit_fn() const { return values[5]; }
    int32_t on_lose_fn() const { return values[6]; }
};

// Eintrag der Regionstabelle (nur in den Ancaria-Kampagnen, 22 Regionen). Bedeutung der Felder offen, roh behalten.
struct RegionEntry {
    struct Sub {
        std::vector<uint32_t> list;
        int32_t values[4] = {};
        uint8_t tail[8] = {};
    };
    uint32_t id = 0;
    std::string name;
    int32_t values[5] = {};
    std::vector<uint32_t> lists[3];
    std::vector<Sub> subs;
};

struct Vectoren {
    std::vector<FunctionBlock> functions;  // Index 0 ist leer (ohne Namen und Länge)
    std::vector<QuestEntry> quests;        // Index 0 ist leer (Kennung 0)
    std::vector<RegionEntry> regions;
    size_t rest = 0;                       // Bytes hinter der dritten Tabelle

    // Index der ersten Funktion mit diesem Namen (Groß- und Kleinschreibung egal), sonst -1.
    int find_function(const std::string& name) const;
    // Index des Questeintrags mit dieser Kennung, sonst -1.
    int find_quest(uint32_t id) const;

    // Namensindex, für viele Abfragen. Wird von find_function bei Bedarf angelegt.
    void build_index() const;

private:
    mutable std::vector<std::pair<std::string, int>> index_;  // kleingeschrieben, sortiert
};

// Wirft std::runtime_error, wenn eine Tabelle über das Dateiende reicht.
Vectoren parse_vectoren(ByteView data);

// Kleinschreibung nach ASCII (Namen der Skripte sind Windows-1252; das Original vergleicht über 0x859690 ohne
// Rücksicht auf Groß- und Kleinschreibung).
std::string ascii_lower(const std::string& s);
bool iequals(const std::string& a, const std::string& b);
bool istarts_with(const std::string& s, const char* prefix);

}  // namespace sacred::script
