#include "game/explored_map.h"

#include "game/save_io.h"

namespace sacred::game {
namespace {

constexpr int kCells = 6400;  // 100 Sektoren zu 64 Zellen

// Die Masken der Exe als erste Spalte und Länge je Zeile (0x8915CC, 0x891328, 0x891409; je Zeile ein Lauf).
struct Run {
    uint8_t first, length;
};
constexpr Run kDay[29] = {{10, 9}, {8, 13}, {7, 15}, {6, 17}, {5, 19}, {4, 21}, {4, 21}, {3, 23}, {3, 23}, {2, 25},
                          {2, 25}, {1, 27}, {1, 27}, {0, 29}, {0, 29}, {0, 29}, {1, 27}, {1, 27}, {2, 25}, {2, 25},
                          {3, 23}, {3, 22}, {3, 22}, {4, 21}, {5, 19}, {6, 17}, {7, 14}, {8, 13}, {10, 9}};
constexpr Run kNight[15] = {{7, 1},  {4, 7},  {3, 9},  {2, 11}, {2, 11}, {1, 13}, {1, 13}, {0, 15},
                            {1, 13}, {1, 13}, {2, 11}, {2, 11}, {3, 9},  {4, 7},  {7, 1}};
constexpr Run kDungeon[15] = {{0, 0}, {0, 0}, {7, 2}, {5, 6}, {4, 7}, {4, 8}, {3, 10}, {3, 10},
                              {4, 8}, {4, 8}, {5, 6}, {7, 2}, {0, 0}, {0, 0}, {0, 0}};

int key_of(int sx, int sy) {
    return sy * 100 + sx;
}

bool in_grid(int sx, int sy) {
    return sx >= 0 && sy >= 0 && sx < 100 && sy < 100;
}

}  // namespace

void ExploredMap::visit(int cx, int cy, StampKind kind) {
    if (cx == last_x_ && cy == last_y_) return;
    last_x_ = cx;
    last_y_ = cy;
    stamp(cx, cy, kind);
    enter(cx >> 6, cy >> 6);
}

void ExploredMap::stamp(int cx, int cy, StampKind kind) {
    const Run* mask = kind == StampKind::Day ? kDay : (kind == StampKind::Night ? kNight : kDungeon);
    const int rows = kind == StampKind::Day ? 29 : 15;
    const int half = rows / 2;
    for (int row = 0; row < rows; ++row)
        for (int k = 0; k < mask[row].length; ++k) set_explored(cx - half + mask[row].first + k, cy - half + row);
}

void ExploredMap::set_explored(int cx, int cy) {
    if (cx < 0 || cy < 0 || cx >= kCells || cy >= kCells) return;
    uint8_t& byte = sectors_[key_of(cx >> 6, cy >> 6)].bits[size_t(((cy & 63) >> 1) * 4 + ((cx & 63) >> 4))];
    const uint8_t bit = uint8_t(1u << (((cx & 63) >> 1) & 7));
    if (byte & bit) return;
    byte |= bit;
    ++revision_;
}

bool ExploredMap::explored(int cx, int cy) const {
    if (cx < 0 || cy < 0 || cx >= kCells || cy >= kCells) return false;
    const Sector* s = sector(cx >> 6, cy >> 6);
    if (!s) return false;
    return (s->bits[size_t(((cy & 63) >> 1) * 4 + ((cx & 63) >> 4))] & (1u << (((cx & 63) >> 1) & 7))) != 0;
}

void ExploredMap::enter(int sx, int sy) {
    if (in_grid(sx, sy)) sectors_[key_of(sx, sy)].entered = true;
}

bool ExploredMap::entered(int sx, int sy) const {
    const Sector* s = sector(sx, sy);
    return s && s->entered;
}

bool ExploredMap::seen(int sx, int sy) const {
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
            if (entered(sx + dx, sy + dy)) return true;
    return false;
}

const ExploredMap::Sector* ExploredMap::sector(int sx, int sy) const {
    if (!in_grid(sx, sy)) return nullptr;
    const auto it = sectors_.find(key_of(sx, sy));
    return it == sectors_.end() ? nullptr : &it->second;
}

void ExploredMap::set_sector(int sx, int sy, const Sector& s) {
    if (!in_grid(sx, sy)) return;
    sectors_[key_of(sx, sy)] = s;
    ++revision_;
}

void ExploredMap::clear_sectors() {
    sectors_.clear();
    last_x_ = last_y_ = -1;
    ++revision_;
}

void ExploredMap::save(SaveWriter& w) const {
    w.count(sectors_.size());
    for (const auto& [key, s] : sectors_) {
        w.i32(key);
        w.boolean(s.entered);
        w.append(s.bits.data(), s.bits.size());
    }
    w.boolean(has_pin_);
    w.f64(pin_x_);
    w.f64(pin_y_);
}

ExploredMap ExploredMap::load(SaveReader& r) {
    ExploredMap m;
    const size_t n = r.count(4 + 1 + 128);
    for (size_t i = 0; i < n; ++i) {
        const int32_t key = r.i32();
        if (key < 0 || key >= 100 * 100) throw std::runtime_error("Kartensektor außerhalb des Rasters");
        Sector& s = m.sectors_[key];
        s.entered = r.boolean();
        for (uint8_t& b : s.bits) b = r.u8();
    }
    m.has_pin_ = r.boolean();
    m.pin_x_ = r.f64();
    m.pin_y_ = r.f64();
    return m;
}

}  // namespace sacred::game
