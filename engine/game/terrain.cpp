#include "game/terrain.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace sacred::game {
namespace {
constexpr int kFlightCeiling = 2;  // a corner height below it leaves room to fly over the cell (0x4EBD93)
}  // namespace

const Cell* Terrain::ground(int cx, int cy) {
    if (cx < 0 || cy < 0 || cx >= kWorldCells || cy >= kWorldCells) return nullptr;
    const SectorData* s = store_.get(cx / kSectorCells, cy / kSectorCells);
    if (!s) return nullptr;
    return &s->ls.sector.cell(cx % kSectorCells, cy % kSectorCells);
}

BuildingRef Terrain::building(int cx, int cy) {
    BuildingRef r;
    const Cell* g = ground(cx, cy);
    if (!g) return r;
    const int ax = cx + g->anchor_dx, ay = cy + g->anchor_dy;
    if (ax < 0 || ay < 0 || ax >= kWorldCells || ay >= kWorldCells) return r;
    const SectorData* s = store_.get(ax / kSectorCells, ay / kSectorCells);
    if (!s) return r;
    const size_t idx = size_t(ay % kSectorCells) * kSectorCells + size_t(ax % kSectorCells);
    for (uint32_t i = s->ls.static_start[idx]; i < s->ls.static_start[idx + 1]; ++i) {
        const StaticObject& o = s->ls.statics[i];
        if (o.flags & kStaticBuilding) {
            r.valid = true;
            r.anchor_x = ax;
            r.anchor_y = ay;
            r.index = o.index;
            r.flags = o.flags;
            return r;
        }
    }
    return r;
}

const Terrain::Floors& Terrain::floors_of(const BuildingRef& b) {
    auto it = floors_.find(b.index);
    if (it != floors_.end()) return it->second;
    Floors f;
    f.sector_x = b.anchor_x / kSectorCells;
    f.sector_y = b.anchor_y / kSectorCells;
    const StaticObject self = store_.read_static(b.index);
    f.list.push_back(self);
    // Kinder: erstes über +0x17, weitere über +0x1F (docs/module-world.md "Ketten", 0x635440).
    uint32_t c = self.has_child() ? self.first_child : 0;
    for (int guard = 0; c != 0 && c != kNoLink && guard < 16; ++guard) {
        const StaticObject child = store_.read_static(c);
        f.list.push_back(child);
        c = child.next;
    }
    return floors_.emplace(b.index, std::move(f)).first->second;
}

int Terrain::floor_count(const BuildingRef& b) {
    if (!b.valid) return 0;
    return int(floors_of(b).list.size()) - 1;
}

const Cell* Terrain::floor_cell(const BuildingRef& b, int floor, int cx, int cy, bool* has_floor) {
    if (has_floor) *has_floor = false;
    if (!b.valid || floor < 1) return nullptr;
    const Floors& f = floors_of(b);
    if (floor >= int(f.list.size())) return nullptr;
    const SectorData* s = store_.get(f.sector_x, f.sector_y);
    if (!s) return nullptr;
    const size_t layer = f.list[size_t(floor)].floor_layer;
    if (layer == 0 || layer >= s->layers.size()) return nullptr;
    if (has_floor) *has_floor = true;
    return s->layers[layer].at(cx, cy);
}

const Cell* Terrain::level_cell(int cx, int cy, int floor) {
    if (floor <= 0) return ground(cx, cy);
    const BuildingRef b = building(cx, cy);
    if (!b.valid) return ground(cx, cy);
    bool has = false;
    const Cell* c = floor_cell(b, floor, cx, cy, &has);
    return has ? c : ground(cx, cy);
}

bool Terrain::cell_walkable(const Cell* c) {
    if (!c) return false;
    const int nib = c->ground & 0x0F;
    return nib != 1 && nib != 2 && !(c->flags & 0x08);
}

bool Terrain::walkable(int cx, int cy, int floor) {
    const Cell* c = level_cell(cx, cy, floor);
    if (!cell_walkable(c)) return false;
    if (doors_) {
        const int s = doors_->door_state(cx, cy, floor);
        if (s >= 0) return s == 1;
    }
    return true;
}

bool Terrain::passable(int cx, int cy, int floor, bool flying) {
    if (walkable(cx, cy, floor)) return true;
    if (!flying) return false;
    const Cell* c = level_cell(cx, cy, floor);
    if (!c || (c->ground & 0x0F) != 2) return false;
    if (*std::min_element(std::begin(c->height), std::end(c->height)) >= kFlightCeiling) return false;
    return !doors_ || doors_->door_state(cx, cy, floor) != 0;
}

bool Terrain::spell_passes(int cx, int cy, int floor) {
    if (walkable(cx, cy, floor)) return true;
    const Cell* c = level_cell(cx, cy, floor);
    return c && (c->ground & 0x0F) == 2;
}

bool Terrain::mount_blocked(int cx, int cy, int floor) {
    const Cell* c = level_cell(cx, cy, floor);
    if (!c) return false;
    const int nib = c->ground & 0x0F;
    return nib == 3 || (nib >= 5 && nib <= 9);
}

double Terrain::interpolate(const int8_t h[4], double fx, double fy, double scale) {
    // Rautenmitte bei fx = fy = 0,5; dx in Einheiten von 48 Pixeln (rechts positiv), dy von 24 (unten positiv).
    const double dx = fx - fy, dy = fx + fy - 1.0;
    const double c = (double(h[0]) + h[1] + h[2] + h[3]) * 0.25;
    const double side = dx >= 0 ? h[2] : h[0];  // rechts oder links
    const double vert = dy >= 0 ? h[3] : h[1];  // unten oder oben
    return (c + std::fabs(dx) * (side - c) + std::fabs(dy) * (vert - c)) * scale;
}

double Terrain::stand_height(double ux, double uy, int floor) {
    const int cx = unit_to_cell(ux), cy = unit_to_cell(uy);
    const double fx = ux / kCellUnits - cx, fy = uy / kCellUnits - cy;
    const Cell* c = nullptr;
    double extra = 0;
    if (floor > 0) {
        const BuildingRef b = building(cx, cy);
        bool has = false;
        if (b.valid) {
            c = floor_cell(b, floor, cx, cy, &has);
            if (has && floor >= 2) extra = floors_of(b).list[size_t(floor)].floor_height * 28.0;
        }
    }
    if (!c) c = ground(cx, cy);  // wo das Raster keine Zelle hat, die des Bodens (0x636520)
    if (!c) return extra;
    return interpolate(c->height2, fx, fy, 2.5) + extra;
}

double Terrain::cell_stand_px(int cx, int cy, int floor) {
    return stand_height(cell_center_units(cx), cell_center_units(cy), floor) * kModelPixels * kViewCos;
}

bool Terrain::belongs_upstairs(int cx, int cy) {
    const Cell* g = ground(cx, cy);
    if (!g || !(g->flags & 1)) return false;
    const int nib = g->ground & 0x0F;
    if (nib != 1 && nib != 2) return false;
    bool has = false;
    floor_cell(building(cx, cy), 1, cx, cy, &has);
    return has && walkable(cx, cy, 1);
}

LevelChange Terrain::enter_cell(int cx, int cy, int floor, bool& on_stairs) {
    LevelChange r;
    r.floor = floor;
    const Cell* g = ground(cx, cy);
    if (!g) return r;
    const bool building_cell = (g->flags & 1) != 0;
    // Eine Ebene außer dem Boden nur auf Gebäudezellen (0x634EC0 in 0x5FCCB0).
    if (floor > 0 && !building_cell) {
        r.floor = 0;
        r.changed = true;
        on_stairs = false;
        return r;
    }
    const BuildingRef b = building(cx, cy);
    const Cell* c = floor > 0 ? level_cell(cx, cy, floor) : g;
    if (!c) c = g;
    const int nib = c->ground & 0x0F;
    if (nib >= 5 && nib <= 8) {
        if (!on_stairs && floor > 0 && b.valid) {
            const int step = nib == 5 ? 1 : nib == 6 ? -1 : nib == 7 ? 2 : -2;
            const int target = floor + step;
            if (target <= 0) {
                r.floor = 0;
                r.changed = true;
                on_stairs = true;
            } else if (target <= floor_count(b)) {
                r.floor = target;
                r.dx += c->anchor_dx;  // Versatz der Treppenzelle: wo die Treppe auf dem anderen Raster ankommt
                r.dy += c->anchor_dy;
                r.changed = true;
                on_stairs = true;
            }
        }
    } else {
        on_stairs = false;
    }
    if (nib == 9 && building_cell && floor == 0 && b.valid && floor_count(b) >= 1) {
        r.floor = 1;
        r.changed = true;
    } else if (nib == 10 && floor > 0) {
        r.floor = 0;
        r.changed = true;
    } else if (floor == 0 && belongs_upstairs(cx, cy)) {
        r.floor = 1;
        r.changed = true;
    }
    if (r.floor > 0) r.building = b;
    return r;
}

}  // namespace sacred::game
