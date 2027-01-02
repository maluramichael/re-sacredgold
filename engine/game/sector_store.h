#pragma once
// Geladene Sektoren für Spiel und Darstellung: ein Sektor mit den Ketten seiner Zellen (wie
// world::LoadedSector) und den Zellrastern seiner Innenraumlagen (Stockwerke der Gebäude), die das Laufen auf
// einem Stockwerk braucht. Ohne Windows-Header; das Nachladen im Hintergrund macht engine/scene (Streamer) und
// legt fertige Sektoren mit insert ab. Alles hier läuft im Hauptfaden.
//
// Innenraumlagen (OpenSacred docs/re/movement.md "Which cells may be walked on", "The layers"; Kopf in
// docs/module-world.md "sectors.wldx"): Lagenkopf k >= 1 des Sektors beschreibt ein Raster von Breite x Höhe
// Zellen ab der globalen Zelle (x, y), 32 Byte je Zelle wie der Boden, Zeile für Zeile, ab Offset im entpackten
// Block. Ein Stockwerk eines Gebäudes nennt seine Lage mit Static.PAK +0x2D (Index ab 1).
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "world/objects.h"
#include "world/sectors.h"
#include "world/world.h"

namespace sacred {
class Vfs;
}

namespace sacred::game {

struct LayerGrid {
    int x0 = 0, y0 = 0, width = 0, height = 0;
    std::vector<Cell> cells;
    const Cell* at(int cx, int cy) const {
        const int c = cx - x0, r = cy - y0;
        if (c < 0 || r < 0 || c >= width || r >= height) return nullptr;
        return &cells[size_t(r) * size_t(width) + size_t(c)];
    }
};

struct SectorData {
    LoadedSector ls;                // Zellen, Bodenauflagen und Statics der Lage 0 in Kettenfolge
    std::vector<LayerGrid> layers;  // Index wie die Lagenköpfe, [0] (der Boden selbst) bleibt leer
    size_t bytes = 0;               // grob belegter Speicher
};

// Lädt einen Sektor mit seinen Lagen. Die Archive gehören dem Aufrufer (RandomAccessFile ist nicht
// threadsicher: jeder Faden braucht eigene).
std::shared_ptr<SectorData> load_sector_data(const SectorArchive& sectors, const StaticArchive& statics,
                                             const FloorArchive& floors, const SectorKey& key);

// Eigene Archive für einen Faden.
struct WorldArchives {
    explicit WorldArchives(const Vfs& vfs);
    SectorArchive sectors;
    StaticArchive statics;
    FloorArchive floors;
};

class SectorStore {
public:
    // max_sectors: Obergrenze, über der trim() entfernte Sektoren freigibt.
    explicit SectorStore(const Vfs& vfs, size_t max_sectors = 48);

    const SectorArchive& archive() const { return arch_.sectors; }
    bool exists(int sx, int sy) const { return arch_.sectors.find(sx, sy) != nullptr; }
    // Area of the sector (keyx +0x2C0), 0 without one (0x622D50).
    int area(int sx, int sy) const {
        const SectorKey* key = arch_.sectors.find(sx, sy);
        return key ? key->area : 0;
    }

    // Sektor (sx, sy); fehlt er, wird er sofort geladen (zählt als sync_load). nullptr ohne Sektor.
    const SectorData* get(int sx, int sy);
    // Nur nachsehen, nicht laden.
    const SectorData* peek(int sx, int sy) const;
    bool loaded(int sx, int sy) const { return peek(sx, sy) != nullptr; }
    // Fertig geladenen Sektor ablegen (aus dem Hintergrundfaden). false, wenn er schon da war.
    bool insert(int sx, int sy, std::shared_ptr<SectorData> s);

    // Gibt Sektoren außerhalb des Rechtecks [x0, x1] x [y0, y1] frei (am längsten unbenutzte zuerst), bis
    // höchstens max_sectors übrig sind. Sektoren im Rechteck bleiben immer.
    void trim(int x0, int y0, int x1, int y1);
    void set_max_sectors(size_t n) { max_ = n; }

    // Static.PAK-Datensatz (für Stockwerke der Gebäude, die nicht in den Zellketten liegen).
    StaticObject read_static(uint32_t index) const { return arch_.statics.get(index); }

    size_t size() const { return sectors_.size(); }
    size_t bytes() const;
    uint64_t sync_loads() const { return sync_loads_; }
    uint64_t inserted() const { return inserted_; }
    uint64_t evicted() const { return evicted_; }
    void tick() { ++clock_; }

private:
    struct Slot {
        std::shared_ptr<SectorData> data;
        uint64_t used = 0;
    };
    WorldArchives arch_;
    size_t max_;
    std::map<int, Slot> sectors_;  // y * 100 + x
    // Last hit of get(): path search and drawing ask cell after cell of the same sector.
    int last_id_ = -1;
    Slot* last_ = nullptr;
    mutable uint64_t clock_ = 1;
    uint64_t sync_loads_ = 0, inserted_ = 0, evicted_ = 0;
};

}  // namespace sacred::game
