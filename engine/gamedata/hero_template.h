#pragma once
// Templates/Hero0*.ptx: Heldenvorlagen im AMH-Container (wie die Heldenspielstände save/*.pax).
//
// Aufbau (belegt an den 8 Vorlagen der GOG 2.28 durch tests/test_gamedata.cpp; OpenSacred
// docs/02-data-formats.md §9, openheilig formats/pax-saves.md):
//   0x000 "AMH", 0x1B; u32 @4 = 16; u32 @8 = 556 (Größe der Übersicht); @0x1C 1, @0x20 9, @0x24 2,
//         @0x28 20000; sonst 0 bis 0x100.
//   0x100 16 Plätze x { u32 kennung; u32 offset; u32 größe }, belegt 0-5, 8, 9 (gamedata/am_container.h).
//   Abschnitte folgen in Platzreihenfolge lückenlos, der letzte bis Dateiende. Gepackt: u32 0xBAADC0DE,
//   u32 gepackte Länge, 24 Byte 0, dann zlib; entpackt genau "größe". Ungepackt: "größe" Bytes, außer 0xC4
//   (64 Byte auf der Platte bei 556 im Verzeichnis); deshalb gilt hier die Länge bis zum nächsten Abschnitt.
// Abschnitte: 0xC7 Kreatur (Werte), 0xCA Rucksack, 0xCB zweiter Behälter, 0xC8 Inventar (Items),
// 0xC3 Übersicht, 0xC4 Kurzblock, 0xCD Welt/Quests (822.824 Byte, roh), 0xCE 100 Byte 0.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "gamedata/weapons.h"

namespace sacred {

struct AmhSection {
    uint32_t tag = 0;
    uint32_t offset = 0;
    uint32_t size = 0;  // laut Verzeichnis (entpackt)
    bool compressed = false;
    std::vector<uint8_t> data;  // entpackt
};

// 0xC3: u32 Stufe, u32 Klasse (1..9 wie Creature.pak/Items.pak 1..9), wchar name[32], @0x88 u32 19 und
// 19 x u32 Typ je Ausrüstungsplatz, @0xED 6 Byte Siege je Schwierigkeit (OpenSacred §9).
struct HeroSummary {
    uint32_t level = 0;
    uint32_t hero_class = 0;
    std::string name;  // UTF-8, in den Vorlagen leer
    std::vector<uint32_t> equipment;
    uint8_t wins[6] = {};
    bool hardcore = false;  // @0xF3, his death is for good (0x6058A0, 0x604300)
};

// Kampfkunst/Zauber in 0xC7 ab 1227 (u16 Anzahl, je 22 Byte; openheilig pax-saves.md "The combat-art LIST").
struct HeroArt {
    uint32_t kind = 0;  // 1 Zauber, 2 Kampfkunst
    uint16_t id = 0;
    uint8_t level = 0;       // dauerhafte Stufe (Runen)
    uint8_t temp_level = 0;  // zeitweise Stufe (Items)
    uint16_t flags = 0;      // Bit 0 bekannt (openheilig), in den Vorlagen 0 oder 1
    float regeneration = 0;  // Sekunden
    float factor = 0;        // 1,0 in allen Vorlagen
    float remaining = 0;     // 0,0 in allen Vorlagen
};

// A combo of the hero (0x5813D0): four steps of an art and its level, the wait 1 + the sum of the steps' times, the
// speed of its regeneration and the seconds regenerated, counting up (docs/combat/kampfkuenste.md "Combos"). In the
// original's stream the four follow the arts, u16 count and 38 bytes each with the id 0x200 + index first.
struct HeroCombo {
    uint32_t arts[4] = {};  // art id, 0: no step
    uint16_t levels[4] = {};
    float wait = 1;
    float speed = 1;
    float done = 0;
};
using HeroCombos = std::array<HeroCombo, 4>;
// The foe the hero killed last: the statistics window shows his chance to hit it (0x424250, 0x424000).
struct LastFoe {
    uint32_t type = 0;  // 0: none yet
    int defense = 0;    // as 0x56AA90 gives it, cut to a word
};
constexpr size_t kHeroComboBytes = 38;
constexpr uint16_t kComboId = 0x200;  // the id of the first combo, in the stream and on the bar

// 0xC7 Kreatur: Werte an festen Stellen (OpenSacred §9 "The creature", openheilig "The 0xC7 character stream").
struct HeroStats {
    uint32_t marker_object = 0;        // @16  0xFEEDF00D
    uint32_t marker_creature = 0;      // @263 0xC0DEF00D
    uint32_t equipment[19] = {};       // @435 Objektkennungen im Inventar 0xC8, 0 leer
    uint32_t marker_stats = 0;         // @961 0xDEADBEEF
    uint32_t hero_class = 0;           // @989
    uint32_t experience = 0;           // @993
    uint16_t attributes[6] = {};       // @997 mit Items
    uint8_t attribute_spent[6] = {};   // @1009
    uint8_t attribute_item_bits = 0;   // @1015
    uint8_t attribute_points = 0;      // @1016 noch zu verteilen
    uint8_t skills[8] = {};            // @1017 Fertigkeit je Platz, 0 keine
    uint8_t skill_base[8] = {};        // @1025
    uint8_t skill_bonus[8] = {};       // @1033 durch Items
    uint16_t words_1041[3] = {};       // @1041 nicht gelesen (140, 120, 130 in den meisten Vorlagen)
    uint16_t skill_points = 0;         // @1047
    uint16_t skills_to_learn = 0;      // @1049
    uint32_t gold = 0;                 // @1051
    uint16_t base_attributes[6] = {};  // @1055 Klassenwerte auf Stufe 1
    uint16_t level = 0;                // @1067
    std::vector<HeroArt> arts;         // @1227
    HeroCombos combos{};               // behind the arts
};

// Ein Item des Inventars 0xC8: Block mit Typ, Marke 0xFEEDF00D, Objektkennung (u16 @Marke+10), Typ erneut
// (@Marke+14), Namensschlüssel (@Marke+51), Marke 0xBAADC0DE (@Marke+247), Zahl der gesockelten Items
// (@Marke+251), ab Marke+252 deren Wertesätze und der eigene, je 130 Byte (OpenSacred §9 "The inventory").
struct HeroItem {
    uint32_t type = 0;
    uint32_t object_id = 0;
    uint32_t name_key = 0;  // 0: Name des Typs, sonst Hash mit Bit 31
    std::vector<ItemValues> socketed;
    ItemValues values;
};

// Rucksack 0xCA / zweiter Behälter 0xCB: sechs u16 (Nummer, Flags, zwei weitere, Breite, Höhe), 0x400 Byte,
// Raster 256 Zellen zu 12 Byte (Breite x Höhe benutzt), dann Waffensätze, Leiste ... (OpenSacred §9).
struct BackpackCell {
    uint32_t index = 0;  // Zeile * Breite + Spalte (obere linke Zelle des Items)
    uint32_t object_id = 0;
    uint8_t width = 0, height = 0;
    uint32_t type = 0;
};
// Entry of the list of main quest items (cInventoryEntry, 0x5D8280), which condition 3A asks (0x5D8490).
struct HeroQuestItem {
    uint32_t type = 0;
    uint32_t name_key = 0;  // as OriginalObject::name_key; 0 blocks every later entry in the original
};
struct HeroContainer {
    uint16_t header[6] = {};
    uint16_t width() const { return header[4]; }
    uint16_t height() const { return header[5]; }
    std::vector<BackpackCell> cells;
    // Hinter dem Raster fünf Waffensätze zu zwei Hälften von 12 Byte (links, rechts), je zuerst die Objektkennung
    // (OpenSacred §9 "The weapon sets"); hier die belegten Kennungen in dieser Reihenfolge.
    std::vector<uint32_t> weapon_sets;
    // Behind them the five art slots of the taskbar, two banks of 20 bytes each (inventory +0xC90, the second is the
    // Vampiress's night), then the selected weapon set and art slot (+0xD58). Ids, 0 empty.
    std::array<uint16_t, 5> art_slots{};
    std::array<uint16_t, 5> night_art_slots{};
    int art_selected = 0;
    // Behind the fixed part, in the original only of a hero who has received some (0x5DDA30).
    std::vector<HeroQuestItem> quest_items;
};

// Die Leser der einzelnen Ströme, auch für die Spielstände (gamedata/original_save.h): dort steht der Held im selben
// Aufbau zwischen den anderen Objekten. Alle werfen bei zu kurzen Daten.
HeroSummary parse_hero_summary(ByteView section);  // 0xC3
HeroStats parse_hero_stats(ByteView creature);     // 0xC7: Marke 0xFEEDF00D bei 16
HeroContainer parse_hero_container(ByteView v);    // 0xCA, 0xCB und die Behälter im Spielstand
// Bytes of the container at the start of v: 4444 and the entries of its two lists (0x5DDA30).
size_t hero_container_size(ByteView v);
// Ein Item ab seiner Marke 0xFEEDF00D bei data[marker]; false, wenn dort kein Item-Block steht. end: Byte dahinter.
bool read_hero_item(ByteView data, size_t marker, HeroItem& out, size_t* end = nullptr);

class HeroTemplate {
public:
    HeroTemplate() = default;
    static HeroTemplate load(const std::string& path);
    static HeroTemplate parse(ByteView file);

    std::string magic;               // "AMH"
    uint8_t version = 0;             // 0x1B
    uint32_t header_words[10] = {};  // u32 @4 .. @0x28
    std::vector<AmhSection> sections;

    HeroSummary summary;
    HeroStats stats;
    std::vector<HeroItem> items;
    HeroContainer backpack;
    HeroContainer second_container;

    const AmhSection* section(uint32_t tag) const;
};

}  // namespace sacred
