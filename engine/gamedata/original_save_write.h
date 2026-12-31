#pragma once
// Spielstände im Format des Originals schreiben (Save/GAMEnn.PAK, Version 27): gamedata/original_save.h ist das
// Gegenstück zum Lesen. Geschrieben wird nur über einen Grundstand: die Bytes eines echten Spielstands des Originals,
// in dem die bekannten Felder an ihrer Stelle ersetzt werden. Alles, was die Engine nicht kennt (Objektsätze der
// Kreaturen, Partikel, Blut, Ansichten, Wetter, Statistik, die Sektortabelle), bleibt Byte für Byte, wie der Grundstand
// es hat. Ein Stand von Grund auf ist nicht möglich: der Objektabschnitt 0x8E führt jede Kreatur mit KI- und
// Modellzustand.
//
// Ersetzt wird nur an festen Stellen (kein Satz wird länger oder kürzer, keine Kennung ändert sich), die der Leser an
// den Testständen und an der Exe belegt hat; Aufbau, Belege und Grenzen in docs/module-savegame.md "Spielstände des
// Originals schreiben". Die Kopfsummen (0xE8 bis 0xFC, Schreiber 0x61B2D8) werden neu berechnet. Das Original lädt die
// Dateien (Orakel 10.12.2026). Experience, gold and level stand in the save twice; both copies are written, else the
// original kills the hero after loading and he pays the toll of a death (docs/savegame/original.md "Gold").
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "core/image.h"
#include "gamedata/original_save.h"

namespace sacred {

struct OriginalSaveEdit {
    std::optional<std::string> name;           // Name des Spielstands (UTF-8), höchstens 63 Zeichen in Windows-1252
    std::optional<OriginalGameDate> calendar;  // Spielkalender: Kopf, Abschnitt 0x8B und die Zeile in 0x95
    std::optional<OriginalSaveDate> written;   // Uhr des Rechners im Kopf
    Image picture;                             // 128 x 96 im Fenster der Spielstände; leer: Bild bleibt

    struct Hero {
        // Lage in Welteinheiten (wie OriginalHero::x, y), Ebene und Sektorkennung (sectors.keyx +0x24).
        std::optional<double> x, y;
        std::optional<int> floor;
        std::optional<uint32_t> sector;
        // Blickrichtung im Raster; die Länge des gespeicherten Vektors bleibt.
        std::optional<double> dir_x, dir_y;
        std::optional<int> health, max_health;
        std::optional<uint32_t> experience, gold;
        std::optional<int> level, attribute_points, skill_points, skills_to_learn;
        std::optional<std::array<uint8_t, 6>> attribute_spent;
        std::optional<HeroCombos> combos;
    } hero;

    struct Inventory {
        std::vector<HeroItem> items;
        std::array<uint32_t, 19> worn{};
        HeroContainer backpack;
        uint32_t held = 0;
    };
    std::optional<Inventory> inventory;

    // Skriptvariablen nach Namen (Rohbytes wie im Skript); nur Variablen, die der Grundstand schon führt.
    std::map<std::string, int32_t> variables;
    // Questflags (+0x120) nach Index in der Questtabelle; Funktionen, die erledigt sind (+0x50), nach Index.
    std::vector<std::pair<uint32_t, uint32_t>> quest_flags;
    std::vector<uint32_t> functions_done;
    // Aufgedeckte Karte und betretene Sektoren, je Sektorkennung (OriginalSectorMap::id).
    std::vector<OriginalSectorMap> maps;
};

// Baut aus dem Grundstand einen neuen Spielstand. Wirft std::runtime_error, wenn der Grundstand kein lesbarer
// Spielstand der Version 27 ist oder das Ergebnis nicht mehr lesbar wäre. notes bekommt, was nicht übernommen werden
// konnte (unbekannte Variablen, Indizes außerhalb der Tabellen).
std::vector<uint8_t> write_original_save(ByteView base, const OriginalSaveEdit& edit,
                                         std::vector<std::string>* notes = nullptr);

// Die Kopfsummen eines Spielstands neu rechnen (Bytes ab 0x100); das Ergebnis liest der Leser wie zuvor.
void update_original_save_sums(std::vector<uint8_t>& file);
// Stimmen die Kopfsummen mit den Bytes überein (so wie das Original sie schreibt)?
bool original_save_sums_valid(ByteView file);

// Packt einen Abschnitt wie der Packer des Originals (0x607520): 0xBAADC0DE, gepackte Länge, 24 Nullbytes, zlib-Strom.
std::vector<uint8_t> pack_original_section(ByteView raw);

}  // namespace sacred
