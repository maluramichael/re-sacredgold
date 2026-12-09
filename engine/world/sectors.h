#pragma once
// Weltsektoren: World/sectors.keyx (Schlüssel) und World/sectors.wldx (zlib-Blöcke je Sektor).
//
// Formatwissen aus OpenSacred docs/02 §5.1 und §5.2 sowie openheilig formats/world-sectors.md, an allen
// 6.050 Sektoren der GOG 2.28 nachgeprüft in tests/test_world.cpp (siehe docs/module-world.md).
//
// sectors.keyx (WLK v5): Kopf 0x100 (u32 6050, 100, 100, ...), dann 6.050 Datensätze zu 768 Byte:
//   +0x20 u32 Sektorindex y * 100 + x     +0x24 u32 Sektorkennung (Static.PAK +0x0C nennt sie)
//   +0x2C u16[8] Kennungen der Nachbarn   +0x6C u32 Zahl der Lagen (Kopf im dritten Abschnitt)
//   +0xEC u32 Offset in sectors.wldx      +0xF0 u32 gepackte Größe     +0x108 u32 entpackte Größe
//   +0x1D8 u8 Natur des Sektors           +0x2C0 u8 Gebiet             +0x2D8 u32 Musik
//   +0x2E0 u8, +0x2E1 u8 Flüssigkeitsmaterial der Zellen WATERA (0x90) und WATERB (0xA0)
//
// Entpackter Sektor: 0x00 char[32] Name ("Sector x,y", Rest 0xCD), 0x20 4.096 Zellen zu 32 Byte (Zeile für
// Zeile, Zellindex = r * 64 + c, c entlang x, r entlang y), 0x20020 Lagenköpfe zu 36 Byte
// (u32 x, u32 y globale Zelle, u16 Breite, u16 Höhe, u32 Art, u32 Offset ab Blockanfang, u32 Größe,
// 12 Nullbytes), dann die Zellen der Lagen (Innenräume), zuletzt 256 Byte Anhang (Zeiger +0x17C des Sektors,
// 0x638081): +4 u8 Maske der belegten der vier Einträge, ab +5 je 28 Byte, u16 Art zuerst. Art 4: Verlies.
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/file.h"

namespace sacred {

constexpr int kSectorGrid = 100;  // 100 x 100 Sektoren (keyx-Kopf)
constexpr int kSectorCells = 64;  // 64 x 64 Zellen je Sektor
constexpr int kCellBytes = 32;

struct SectorKey {
    uint32_t record = 0;  // Datensatz in sectors.keyx
    int x = 0, y = 0;     // Sektor im 100er-Raster
    uint32_t id = 0;      // Sektorkennung (+0x24)
    std::array<uint16_t, 8> neighbours{};
    uint32_t layer_count = 0;  // +0x6C
    uint32_t wldx_offset = 0, packed_size = 0, unpacked_size = 0;
    uint8_t nature = 0, area = 0;
    uint32_t music = 0;
    uint8_t liquid_a = 0, liquid_b = 0;  // Material der Natur 0x90 und 0xA0 (0..13)
};

// Eine Zelle (32 Byte), Felder nach OpenSacred docs/02 §5.2.
struct Cell {
    uint32_t tile = 0;                    // +0x00 Index in tiles.pak
    uint32_t first_static = 0;            // +0x04 Kopf der Kette in Static.PAK, 0 keine
    uint32_t dynamic = 0;                 // +0x08 in allen Zellen 0
    uint32_t first_floor = 0;             // +0x0C Kopf der Kette in Floor.PAK, 0 keine
    int8_t height[4] = {};                // +0x10 Eckhöhen links, oben, rechts, unten (1 Einheit = 1 Pixel)
    uint8_t light[4] = {};                // +0x14 Ecklicht links, oben, rechts, unten
    int8_t height2[4] = {};               // +0x18 zweite Eckhöhen (worauf Figuren stehen)
    int8_t anchor_dx = 0, anchor_dy = 0;  // +0x1C, +0x1D Versatz zur Ankerzelle des Gebäudes
    uint8_t flags = 0;                    // +0x1E Bit 0 Gebäude, Bit 1 Siedlung, Bit 2 Tür
    uint8_t ground = 0;                   // +0x1F oberes Halbbyte Natur, unteres Begehbarkeit/Lagenwechsel

    uint8_t nature() const { return uint8_t(ground & 0xF0); }
    bool is_liquid() const { return nature() == 0x90 || nature() == 0xA0; }
};

Cell parse_cell(const uint8_t* p);

struct SectorLayer {
    uint32_t x = 0, y = 0;  // globale Zelle der ersten Zelle
    uint16_t width = 0, height = 0;
    uint32_t kind = 0;
    uint32_t offset = 0, size = 0;  // im entpackten Block
};

// Wettereintrag aus dem Anhang eines Sektors (28 Byte, gelesen von 0x625290 nach OpenSacred): Art 0 Regen, 1 Nebel, 2
// Schnee; vier Zeiten in
// Sekunden (kürzeste und längste Zeit aus, kürzeste und längste Zeit an), dann kleinste und größte Stärke. Gelesen
// an allen 6.050 Sektoren (tests/test_weather.cpp): 307 Regen, 1.031 Nebel, 46 Schnee.
struct WeatherEntry {
    uint16_t type = 0;
    uint32_t off_min = 0, off_max = 0, on_min = 0, on_max = 0;
    uint8_t lowest = 0, highest = 0;
};

struct Sector {
    SectorKey key;
    std::vector<WeatherEntry> weather;  // belegte Einträge der Arten 0 bis 2 (Wetter), in der Reihenfolge des Anhangs
    std::string name;
    std::vector<Cell> cells;          // 4.096
    std::vector<SectorLayer> layers;  // erster Kopf ist der Boden selbst (Größe 0)
    std::vector<uint8_t> raw;         // ganzer entpackter Block (Lagenzellen über SectorLayer::offset)

    const Cell& cell(int c, int r) const { return cells[size_t(r) * kSectorCells + size_t(c)]; }
    bool dungeon = false;  // wie 0x622E20: ein belegter Eintrag des Anhangs hat die Art 4
};

class SectorArchive {
public:
    // Pfade zu World/sectors.keyx und World/sectors.wldx.
    SectorArchive(const std::string& keyx_path, const std::string& wldx_path);

    uint32_t count() const { return uint32_t(keys_.size()); }
    const SectorKey& key(uint32_t record) const { return keys_.at(record); }
    // Schlüssel des Sektors (x, y), nullptr, wenn es ihn nicht gibt.
    const SectorKey* find(int x, int y) const;
    int header_field(int i) const { return header_[size_t(i)]; }

    // Entpackt und zerlegt einen Sektor.
    Sector load(const SectorKey& key) const;
    // Nur die entpackten Bytes (für Prüfungen).
    std::vector<uint8_t> inflate(const SectorKey& key) const;

private:
    std::vector<SectorKey> keys_;
    std::vector<int32_t> by_index_;  // y * 100 + x -> Datensatz, -1 ohne Sektor
    std::array<int, 6> header_{};
    std::unique_ptr<RandomAccessFile> wldx_;
};

}  // namespace sacred
