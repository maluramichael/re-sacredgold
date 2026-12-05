#include "rules/inventory.h"

#include <algorithm>

namespace sacred::rules {

InventoryGrid::InventoryGrid(int width, int height)
    : width_(std::max(0, width)), height_(std::max(0, height)), cells_(size_t(width_) * size_t(height_), 0) {}

uint32_t InventoryGrid::at(int x, int y) const {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return 0;
    return cells_[size_t(y) * size_t(width_) + size_t(x)];
}

bool InventoryGrid::fits(int x, int y, ItemFootprint s, uint32_t ignore) const {
    if (s.width == 0 || s.height == 0) return false;
    if (x < 0 || y < 0 || x + s.width > width_ || y + s.height > height_) return false;
    for (int dy = 0; dy < s.height; ++dy)
        for (int dx = 0; dx < s.width; ++dx) {
            const uint32_t c = at(x + dx, y + dy);
            if (c != 0 && c != ignore) return false;
        }
    return true;
}

bool InventoryGrid::place(uint32_t object_id, int x, int y, ItemFootprint s) {
    if (object_id == 0 || find(object_id) || !fits(x, y, s)) return false;
    for (int dy = 0; dy < s.height; ++dy)
        for (int dx = 0; dx < s.width; ++dx) cells_[size_t(y + dy) * size_t(width_) + size_t(x + dx)] = object_id;
    items_.push_back({object_id, x, y, s});
    return true;
}

bool InventoryGrid::find_free(ItemFootprint s, int& x, int& y) const {
    for (int cx = 0; cx < width_; ++cx)
        for (int cy = 0; cy < height_; ++cy)
            if (fits(cx, cy, s)) {
                x = cx;
                y = cy;
                return true;
            }
    return false;
}

bool InventoryGrid::add(uint32_t object_id, ItemFootprint s, int* out_x, int* out_y) {
    int x = 0, y = 0;
    if (!find_free(s, x, y) || !place(object_id, x, y, s)) return false;
    if (out_x) *out_x = x;
    if (out_y) *out_y = y;
    return true;
}

bool InventoryGrid::remove(uint32_t object_id) {
    auto it = std::find_if(items_.begin(), items_.end(), [&](const GridItem& g) { return g.object_id == object_id; });
    if (it == items_.end()) return false;
    for (uint32_t& c : cells_)
        if (c == object_id) c = 0;
    items_.erase(it);
    return true;
}

const GridItem* InventoryGrid::find(uint32_t object_id) const {
    for (const GridItem& g : items_)
        if (g.object_id == object_id) return &g;
    return nullptr;
}

int InventoryGrid::free_cells() const {
    return static_cast<int>(std::count(cells_.begin(), cells_.end(), 0u));
}

}  // namespace sacred::rules
