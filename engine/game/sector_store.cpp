#include "game/sector_store.h"

#include <algorithm>
#include <vector>

#include "assets/vfs.h"

namespace sacred::game {

std::shared_ptr<SectorData> load_sector_data(const SectorArchive& sectors, const StaticArchive& statics,
                                             const FloorArchive& floors, const SectorKey& key) {
    auto out = std::make_shared<SectorData>();
    LoadedSector& ls = out->ls;
    ls.sector = sectors.load(key);
    // Innenraumlagen aus dem entpackten Block (Kopf belegt in docs/module-world.md: Größe Breite * Höhe * 32,
    // Offset ab Blockanfang), danach wird der Block nicht mehr gebraucht.
    const std::vector<uint8_t>& raw = ls.sector.raw;
    out->layers.resize(ls.sector.layers.size());
    for (size_t k = 1; k < ls.sector.layers.size(); ++k) {
        const SectorLayer& L = ls.sector.layers[k];
        const size_t n = size_t(L.width) * size_t(L.height);
        if (n == 0 || L.offset > raw.size() || n > (raw.size() - L.offset) / kCellBytes) continue;
        LayerGrid& g = out->layers[k];
        g.x0 = int(L.x);
        g.y0 = int(L.y);
        g.width = L.width;
        g.height = L.height;
        g.cells.resize(n);
        for (size_t i = 0; i < n; ++i) g.cells[i] = parse_cell(&raw[L.offset + i * kCellBytes]);
    }
    ls.sector.raw.clear();
    ls.sector.raw.shrink_to_fit();
    // Ketten wie world::load_sector (docs/module-world.md "Ketten"): lineare Listen, die Obergrenze schützt nur
    // gegen kaputte Daten.
    const size_t n = ls.sector.cells.size();
    ls.floor_start.resize(n + 1);
    ls.static_start.resize(n + 1);
    const uint32_t floor_count = floors.count(), static_count = statics.count();
    for (size_t i = 0; i < n; ++i) {
        const Cell& c = ls.sector.cells[i];
        ls.floor_start[i] = uint32_t(ls.floors.size());
        for (uint32_t f = c.first_floor, guard = 0; f != 0 && f < floor_count && guard < 4096; ++guard) {
            ls.floors.push_back(floors.get(f));
            f = ls.floors.back().next;
        }
        ls.static_start[i] = uint32_t(ls.statics.size());
        for (uint32_t s = c.first_static, guard = 0; s != 0 && s < static_count && guard < 4096; ++guard) {
            ls.statics.push_back(statics.get(s));
            s = ls.statics.back().next;
        }
    }
    ls.floor_start[n] = uint32_t(ls.floors.size());
    ls.static_start[n] = uint32_t(ls.statics.size());
    size_t bytes = sizeof(SectorData) + n * sizeof(Cell) + (n + 1) * 8 + ls.floors.size() * sizeof(FloorPatch) +
                   ls.statics.size() * sizeof(StaticObject);
    for (const LayerGrid& g : out->layers) bytes += g.cells.size() * sizeof(Cell);
    out->bytes = bytes;
    return out;
}

WorldArchives::WorldArchives(const Vfs& vfs)
    : sectors(vfs.require("World/sectors.keyx"), vfs.require("World/sectors.wldx")),
      statics(vfs.require("World/Static.PAK")),
      floors(vfs.require("World/Floor.PAK")) {}

SectorStore::SectorStore(const Vfs& vfs, size_t max_sectors) : arch_(vfs), max_(max_sectors) {}

const SectorData* SectorStore::peek(int sx, int sy) const {
    const int id = sy * kSectorGrid + sx;
    if (id == last_id_) return last_->data.get();
    auto it = sectors_.find(id);
    return it == sectors_.end() ? nullptr : it->second.data.get();
}

const SectorData* SectorStore::get(int sx, int sy) {
    if (sx < 0 || sy < 0 || sx >= kSectorGrid || sy >= kSectorGrid) return nullptr;
    const int id = sy * kSectorGrid + sx;
    if (id == last_id_) {
        last_->used = clock_;
        return last_->data.get();
    }
    auto it = sectors_.find(id);
    if (it != sectors_.end()) {
        it->second.used = clock_;
        last_id_ = id;
        last_ = &it->second;
        return it->second.data.get();
    }
    const SectorKey* key = arch_.sectors.find(sx, sy);
    if (!key) return nullptr;
    ++sync_loads_;
    Slot s;
    s.data = load_sector_data(arch_.sectors, arch_.statics, arch_.floors, *key);
    s.used = clock_;
    return sectors_.emplace(id, std::move(s)).first->second.data.get();
}

bool SectorStore::insert(int sx, int sy, std::shared_ptr<SectorData> s) {
    if (!s) return false;
    const int id = sy * kSectorGrid + sx;
    if (sectors_.count(id)) return false;
    Slot slot;
    slot.data = std::move(s);
    slot.used = clock_;
    sectors_.emplace(id, std::move(slot));
    ++inserted_;
    return true;
}

void SectorStore::trim(int x0, int y0, int x1, int y1) {
    while (sectors_.size() > max_) {
        int victim = -1;
        uint64_t oldest = UINT64_MAX;
        for (const auto& kv : sectors_) {
            const int sx = kv.first % kSectorGrid, sy = kv.first / kSectorGrid;
            if (sx >= x0 && sx <= x1 && sy >= y0 && sy <= y1) continue;
            if (kv.second.used < oldest) {
                oldest = kv.second.used;
                victim = kv.first;
            }
        }
        if (victim < 0) break;
        if (victim == last_id_) last_id_ = -1;
        sectors_.erase(victim);
        ++evicted_;
    }
}

size_t SectorStore::bytes() const {
    size_t b = 0;
    for (const auto& kv : sectors_) b += kv.second.data->bytes;
    return b;
}

}  // namespace sacred::game
