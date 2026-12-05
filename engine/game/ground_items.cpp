#include "game/ground_items.h"

#include <algorithm>

namespace sacred::game {

GroundItem& GroundItems::add(GroundItem g) {
    g.id = next_id_++;
    g.taken = false;
    items_.push_back(g);
    return items_.back();
}

GroundItem* GroundItems::find(uint32_t id) {
    for (GroundItem& g : items_)
        if (g.id == id && !g.taken) return &g;
    return nullptr;
}

GroundItem* GroundItems::nearest(double x, double y, int floor, double radius) {
    GroundItem* best = nullptr;
    double best_d = radius * radius;
    for (GroundItem& g : items_) {
        if (g.taken || g.floor != floor) continue;
        const double dx = g.x - x, dy = g.y - y, d = dx * dx + dy * dy;
        if (d <= best_d) {
            best_d = d;
            best = &g;
        }
    }
    return best;
}

bool GroundItems::take(uint32_t id) {
    GroundItem* g = find(id);
    if (!g) return false;
    g->taken = true;
    return true;
}

void GroundItems::compact() {
    items_.erase(std::remove_if(items_.begin(), items_.end(), [](const GroundItem& g) { return g.taken; }),
                 items_.end());
}

size_t GroundItems::present() const {
    size_t n = 0;
    for (const GroundItem& g : items_) n += g.taken ? 0 : 1;
    return n;
}

}  // namespace sacred::game
