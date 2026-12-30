#pragma once
// Spielstände des Originals, Save/GAMEnn.PAK (Sacred Gold 2.28, Version 27). Nur Lesen; geschrieben wird immer das
// eigene Format (game/savegame.h). Behälter: gamedata/am_container.h mit der Kennung "AMS".
//
// Gelesen wird, was an der Exe (Schreiber cEngine::save 0x619BF0 und die Funktionen dahinter) oder an Ständen mit
// bekanntem Zustand belegt ist; Aufbau und Belege in docs/module-savegame.md "Spielstände des Originals". Wetter,
// Partikel und Statistik werden übersprungen; von der Karte die aufgedeckten Bits je Sektor gelesen.
// Alle Längen werden geprüft; beschädigte Dateien werfen std::runtime_error (oder std::out_of_range).
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "core/image.h"
#include "gamedata/hero_template.h"

namespace sacred {

constexpr uint8_t kOriginalSaveVersion = 27;  // 2.28; ältere Stände (21 bis 26) sind nicht geprüft

struct OriginalSaveDate {  // Uhr des Rechners beim Speichern
    int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
};

struct OriginalGameDate {  // Spielkalender (steht auch als Text im Abschnitt 0x95)
    int year = 0, month = 0, day = 0, hour = 0, minute = 0;
};

// Was das Fenster der Spielstände braucht; dafür wird nichts entpackt.
struct OriginalSaveInfo {
    uint32_t hero_class = 0;  // 1 Seraphim ... 9 Dämonin
    bool underworld = false;  // Feldzug
    bool network = false;     // Mehrspieler-Stand
    int difficulty = 0;       // 0 Bronze ... 4 Niob
    OriginalSaveDate written;
    OriginalGameDate calendar;
    std::string name;     // UTF-8 (in der Datei Windows-1252)
    Image picture;        // 128 x 96, leer: keins
    HeroSummary summary;  // Abschnitt 0xC3: Stufe, Klasse, Name des Helden, Typen der Ausrüstung
};

struct OriginalQuestState {
    bool valid = false;           // false: Abschnitt nicht verstanden, die Listen sind leer
    uint32_t function_count = 0;  // Länge der Funktionstabelle (wie Vectoren.bin)
    struct Done {
        uint32_t index = 0;
        std::string name;
    };
    std::vector<Done> done;  // Funktionen mit "erledigt" (+0x50)
    struct Quest {
        uint32_t id = 0;
        uint32_t flags = 0;  // +0x120, wie script::QuestFlag
    };
    std::vector<Quest> quests;  // alle Einträge der Questtabelle
    struct Variable {
        std::string name;  // Rohbytes Windows-1252 wie im Skript
        int32_t value = 0;
    };
    std::vector<Variable> variables;
    struct Dialog {  // Dialogtabelle, nur Einträge mit einer Kreatur
        std::string name;
        int32_t image = 0;      // +0x48
        uint32_t creature = 0;  // +0x4C, Objektkennung
    };
    std::vector<Dialog> dialogs;
    // Questbuch (Einträge zu 0x174 Byte, 0xAAD3A4) in seiner Reihenfolge; Textschlüssel ohne Bit 31.
    struct BookEntry {
        int32_t quest = 0;
        int32_t state = 0;       // 1, 2 läuft, 100 gewonnen, 101 verloren (0x6B0908)
        bool on_object = false;  // Kompass auf eine Kreatur, x und y sind dann ihre Zelle beim Speichern
        int x = 0, y = 0, radius = 0;
        uint32_t title = 0;  // 0 keiner
        std::vector<uint32_t> lines;
        int chapter = 0;  // +0x168 (im Speicher +0x16C, 0x6B089C), 0 wie das erste
    };
    std::vector<BookEntry> book;
    bool book_valid = false;
    // Funktionen je Objekt (+0x358 des Skriptmanagers, Sätze zu 68 Byte): die Todesfunktion ohne Vorsatz,
    // "See:<Name>" beim ersten Sehen, "Take:" und "Use:" an Gegenständen. Reihenfolge wie im Stand.
    struct Function {
        uint32_t object = 0;
        std::string name;
    };
    std::vector<Function> functions;
    bool functions_valid = false;
    // Stellen im entpackten Abschnitt 0xA1 für den Schreiber (gamedata/original_save_write.h): erster Satz der
    // Funktionen (zu 84 Byte), der Quests (zu 292) und der Variablen (zu 36). 0: nicht gelesen.
    size_t functions_at = 0, quests_at = 0, variables_at = 0;
    // The save's second copy of the hero's experience, gold and level (written at 0x467246, checked at 0x46A2D7): if
    // one of them differs from the hero, the original kills him right after loading.
    struct HeroCheck {
        uint32_t experience = 0, gold = 0, level = 0;
    };
    std::optional<HeroCheck> hero_check;
    size_t hero_check_at = 0;  // of the key in the unpacked section, 0: not found
};

struct OriginalHero {
    uint32_t object_id = 0;
    double x = 0, y = 0;          // Welteinheiten
    int floor = 0;                // Ebene
    double dir_x = 0, dir_y = 0;  // Blickrichtung im Raster, Länge 1; 0, 0 unbekannt
    int health = 0, max_health = 0;
    // Held im Aufbau der Heldendateien: stats, items (nur die des Helden), backpack, second_container, summary.
    HeroTemplate data;
    LastFoe last_foe;
    uint32_t held = 0;  // Objektkennung des Gegenstands am Mauszeiger (steht in data.items), 0 keiner
    bool riding = false;
    // Stellen der Marke 0xFEEDF00D im entpackten Abschnitt 0xA0 für den Schreiber: des Helden und des gesteuerten
    // Objekts (beritten das Pferd, sonst dieselbe Stelle).
    size_t marker = 0, control_marker = 0;
    uint32_t horse_type =
        0;  // Typ des Pferdes, das der Held reitet (nur mit riding); Klasse und Stufe sind nicht gelesen
};

// Grunddaten eines Objekts der Welt (cObject 0x449AA0, docs/module-savegame.md "Die Welt").
struct OriginalObject {
    uint32_t id = 0;
    uint32_t category = 0;  // Items.pak +0x2E des Typs
    uint32_t type = 0;
    uint32_t flags = 0;   // +0x14
    double x = 0, y = 0;  // Welteinheiten; beide 0: nicht in der Welt (getragen)
    int floor = 0;
    uint32_t sector = 0;    // +0x18, Sektorkennung (sectors.keyx +0x24)
    uint32_t trigger = 0;   // +0x34, Nummer in der Auslösertabelle, 0 keiner
    uint32_t name_key = 0;  // +0x3C
};

constexpr uint32_t kOriginalContainerEmptied = 0x4000;  // +0x14 eines Behälters (cChest3D)

// Eine Kreatur (cCreature 0x54B3D0), nicht der Held und nicht das Tier, das er reitet.
struct OriginalCreature {
    OriginalObject object;
    int health = 0, max_health = 0;   // Leben 0 oder weniger: tot
    uint32_t side = 0;                // +0x1F0, Seite der Feindschaft
    uint32_t mode = 0;                // +0x1F4, Flagwort wie game::Creature::flags (dazu Laufzeitbits)
    double dir_x = 0, dir_y = 0;      // Blickrichtung im Raster, Länge 1; 0, 0 unbekannt
    std::vector<uint32_t> equipment;  // Typen in den belegten Plätzen
};

// Ein Gegenstand, der am Boden liegt; bei Goldhaufen ist item.values.price die Menge.
struct OriginalGroundItem {
    OriginalObject object;
    HeroItem item;
};

// Karte eines Sektors: seine 128 Byte +0x180 (game/explored_map.h) und Flag 0x20000 (betreten).
struct OriginalSectorMap {
    uint32_t id = 0;  // Sektorkennung (sectors.keyx +0x24)
    bool entered = false;
    std::array<uint8_t, 128> bits{};
};

// Eine Auslösefläche (SetBaseTrigger) aus der Liste ihres Sektors.
struct OriginalBox {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0, layer = 0;  // Zellen, einschließlich
    std::string name;                               // Rohbytes wie in den Skripten
};

struct OriginalWorld {
    bool valid = false;                       // false: nicht verstanden, die Listen sind leer
    std::vector<OriginalCreature> creatures;  // in der Reihenfolge der Objektkennungen
    std::vector<OriginalObject> containers;   // Objekte der Kategorie 4
    std::vector<OriginalGroundItem> ground;
    std::vector<OriginalObject> lying;  // alles übrige Ungetragene in der Welt, auch Zierde aus Skripten
    std::vector<OriginalObject> doors;  // Objekte der Kategorie 10
    // Zustandswort (+0x0A) je Auslösernummer: Bit 0 offen, Bit 15 gesperrt.
    std::vector<uint16_t> trigger_states;
    // Sektorkennungen aus Abschnitt 0x81 (+0x30 des Sektors): Init gelaufen (Bit 0x400), um den Helden (Bit 0x800).
    std::vector<uint32_t> init_sectors, active_sectors;
    std::vector<OriginalBox> boxes;       // alle Auslöseflächen, je Sektor in seiner Reihenfolge
    std::vector<OriginalSectorMap> maps;  // nur Sektoren mit Aufgedecktem oder betretene
    // Stelle des Satzes jedes Sektors (sein Flagwort) im entpackten Abschnitt 0x81 für den Schreiber, je Sektorkennung;
    // Platz 0 und nicht gelesene Sektoren stehen auf 0.
    std::vector<size_t> sector_at;
};

struct OriginalSave {
    OriginalSaveInfo info;
    OriginalHero hero;
    OriginalQuestState quests;
    OriginalWorld world;
    std::vector<std::string> notes;  // Übersprungenes und Auffälliges (fürs Log)
};

OriginalSaveInfo read_original_save_info(ByteView file);
OriginalSave read_original_save(ByteView file);

// Der Queststand allein (Abschnitt 0xA1, entpackt); valid = false, wenn der Aufbau nicht passt.
OriginalQuestState read_original_quest_state(ByteView section);

}  // namespace sacred
