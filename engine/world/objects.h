#pragma once
// Statische Objekte (World/Static.PAK) und Bodenauflagen (World/Floor.PAK), beide OBJ v1 mit Datensätzen
// fester Länge hinter dem Verzeichnis (record_file.h). Gelesen werden sie kettenweise je Zelle.
//
// Static.PAK, 64 Byte (sObjectStatic), Formatwissen aus OpenSacred docs/02 §5.5 und §6.1 sowie openheilig
// formats/world-sectors.md und formats/footprints.md, belegt an allen 1.038.014 Datensätzen (test_world):
//   +0x00 u32 eigener Index     +0x04 u32 Typ (Datensatz in Items.pak)   +0x08 u32 Flags
//   +0x0C u16 Sektorkennung     +0x0E i32 x, +0x12 i32 y: Lage in Schrägansicht-Pixeln, 48 (cx - cy) und
//                               24 (cx + cy) für die globale Zelle (cx, cy) plus Feinversatz; obere linke
//                               Ecke des Sprites
//   +0x17 u32 erstes Kind (0 oder 0xCDCDCDCD: keins)   +0x1B u32 Eltern   +0x1F u32 nächstes der Kette
//   +0x27 u32 Auslöser          +0x2B u16 Maske (0 oder ein Bit 1..16)   +0x2D u8 Lage eines Stockwerks
//   +0x2E u8[5] Miniatur: ohne Flag 0x40 x, y, Seitenlänge im Atlas; mit 0x40 Spalten, Zeilen, Drehung
//               (1/256 Umdrehung), Taktteiler, Bilder
//   +0x33 u8 Höhe eines oberen Stockwerks in Schritten zu 28 Modelleinheiten
// Flags: 0x10 Gebäude, 0x20 Miniatur, 0x40 Miniatur mit Bildfolge, 0x08 Gebäudeteil, 0x800 ohne Schatten;
// Flags & 0x290 werden nicht mit der Welt gezeichnet (OpenSacred docs/02 §6.1).
//
// Floor.PAK, 16 Byte (cPatchIso): +0x00 u32 eigener Index, +0x04 u32 Kachel (untere 17 Bit Bild, obere 15
// Bit Maske, 0 keine), +0x08 u32 0 oder 0xCDCDCDCD, +0x0C u32 nächste Auflage (OpenSacred docs/02 §5.5,
// openheilig formats/world-sectors.md "floor.pak"; die Teilung 17/15 hängt an 90.132 Kacheln > 2^16).
#include <cstdint>
#include <string>

#include "world/record_file.h"

namespace sacred {

enum StaticFlags : uint32_t {
    kStaticPart = 0x08,
    kStaticBuilding = 0x10,
    kStaticMiniature = 0x20,
    kStaticMiniAnimated = 0x40,
    kStaticNoShadow = 0x800,
    kStaticNotDrawn = 0x290,
};

constexpr uint32_t kNoLink = 0xCDCDCDCDu;  // MSVC-Füllmuster: kein Kind

struct StaticObject {
    uint32_t index = 0;
    uint32_t type = 0;
    uint32_t flags = 0;
    uint16_t sector_id = 0;
    int32_t x = 0, y = 0;
    uint32_t first_child = 0;
    uint32_t parent = 0;
    uint32_t next = 0;
    uint32_t trigger = 0;
    uint16_t mask = 0;
    uint8_t floor_layer = 0;
    uint8_t mini[5] = {};
    uint8_t floor_height = 0;

    bool has_child() const { return first_child != 0 && first_child != kNoLink; }
};

struct FloorPatch {
    uint32_t index = 0;
    uint32_t art = 0;   // tiles.pak-Index
    uint32_t mask = 0;  // tiles.pak-Index, 0 keine Maske
    uint32_t fill = 0;
    uint32_t next = 0;
};

class StaticArchive {
public:
    explicit StaticArchive(const std::string& path) : file_(path, "OBJ", 64) {}
    uint32_t count() const { return file_.count(); }
    StaticObject get(uint32_t i) const;
    const RecordFile& file() const { return file_; }

private:
    RecordFile file_;
};

class FloorArchive {
public:
    explicit FloorArchive(const std::string& path) : file_(path, "OBJ", 16) {}
    uint32_t count() const { return file_.count(); }
    FloorPatch get(uint32_t i) const;
    const RecordFile& file() const { return file_; }

private:
    RecordFile file_;
};

StaticObject parse_static(ByteView r);
FloorPatch parse_floor(ByteView r);

}  // namespace sacred
