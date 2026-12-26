#include "flow/places.h"

#include <algorithm>
#include <map>
#include <set>
#include <utility>

#include "world/map_data.h"

namespace sacred::flow {
namespace {

constexpr int kSector = 64;  // cells per sector side
using Grid = std::pair<int, int>;

std::vector<std::vector<SectorPoint>> blocks(const std::vector<SectorPoint>& sectors) {
    std::map<Grid, uint8_t> left;
    for (const SectorPoint& s : sectors) left[{s.x, s.y}] = s.area;
    std::vector<std::vector<SectorPoint>> out;
    while (!left.empty()) {
        std::vector<SectorPoint> block{{left.begin()->first.first, left.begin()->first.second, left.begin()->second}};
        left.erase(left.begin());
        for (size_t i = 0; i < block.size(); ++i)
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const auto it = left.find({block[i].x + dx, block[i].y + dy});
                    if (it == left.end()) continue;
                    block.push_back({it->first.first, it->first.second, it->second});
                    left.erase(it);
                }
        out.push_back(std::move(block));
    }
    return out;
}

// Middle cell of the sector closest to the middle of them all (which may itself lie in a hole).
Grid middle_cell(const std::vector<SectorPoint>& s) {
    long long sx = 0, sy = 0;
    for (const SectorPoint& p : s) sx += p.x, sy += p.y;
    const long long n = static_cast<long long>(s.size());
    const auto dist = [&](const SectorPoint& p) {
        const long long dx = p.x * n - sx, dy = p.y * n - sy;
        return dx * dx + dy * dy;
    };
    const auto best = std::min_element(s.begin(), s.end(),
                                       [&](const SectorPoint& a, const SectorPoint& b) { return dist(a) < dist(b); });
    return {best->x * kSector + kSector / 2, best->y * kSector + kSector / 2};
}

// "tpreinzHQ_6.4a" and "R14_MH_1_rein_ziel" are where a way in arrives; the rest of the name says which.
bool arrival(const std::string& name, std::string& label) {
    const std::string in = "tpreinz", out = "_rein_ziel";
    if (name.size() > in.size() && name.compare(0, in.size(), in) == 0) {
        label = name.substr(name[in.size()] == '_' ? in.size() + 1 : in.size());
        return true;
    }
    if (name.size() > out.size() && name.compare(name.size() - out.size(), out.size(), out) == 0) {
        label = name.substr(0, name.size() - out.size());
        return true;
    }
    return false;
}

Place interior(const std::vector<SectorPoint>& block, const std::vector<NamedPosition>& positions) {
    std::set<Grid> in;
    for (const SectorPoint& s : block) in.insert({s.x, s.y});
    const NamedPosition* best = nullptr;
    bool best_arrival = false;
    std::string best_label;
    for (const NamedPosition& p : positions) {
        if (!in.count({p.x / kSector, p.y / kSector})) continue;
        std::string label = p.name;
        const bool a = arrival(p.name, label);
        // An arrival wins over any other position, then the name that sorts first (the same list on every run).
        if (best && (a < best_arrival || (a == best_arrival && label >= best_label))) continue;
        best = &p, best_arrival = a, best_label = label;
    }
    Place out;
    out.group = PlaceGroup::Interior;
    if (best) {
        out.name = best_label, out.x = best->x, out.y = best->y;
    } else {
        const Grid c = middle_cell(block);
        out.x = c.first, out.y = c.second;
        out.name = "unnamed " + std::to_string(c.first / kSector) + "," + std::to_string(c.second / kSector);
    }
    return out;
}

}  // namespace

std::vector<Place> build_places(const std::vector<SectorPoint>& sectors, const std::vector<NamedPosition>& positions) {
    std::vector<Place> out;
    std::vector<std::vector<SectorPoint>> all = blocks(sectors);
    if (all.empty()) return out;
    const auto main = std::max_element(
        all.begin(), all.end(),
        [](const std::vector<SectorPoint>& a, const std::vector<SectorPoint>& b) { return a.size() < b.size(); });
    size_t count = 0;
    const mapdata::CellPoint* stones = mapdata::portals(&count);
    std::map<uint8_t, std::vector<SectorPoint>> areas;
    std::set<Grid> world;
    for (const SectorPoint& s : *main) areas[s.area].push_back(s), world.insert({s.x, s.y});
    for (size_t i = 0; i < count; ++i)
        if (world.count({stones[i].x / kSector, stones[i].y / kSector}))
            out.push_back({PlaceGroup::Waystone, "Waystone " + std::to_string(i + 1), stones[i].x, stones[i].y});
    for (const auto& [area, list] : areas) {
        const Grid c = middle_cell(list);
        out.push_back({PlaceGroup::Surface, "Area " + std::to_string(area), c.first, c.second});
    }
    const size_t first_interior = out.size();
    for (auto it = all.begin(); it != all.end(); ++it)
        if (it != main) out.push_back(interior(*it, positions));
    std::sort(out.begin() + static_cast<std::ptrdiff_t>(first_interior), out.end(), [](const Place& a, const Place& b) {
        return a.name != b.name ? a.name < b.name : std::make_pair(a.x, a.y) < std::make_pair(b.x, b.y);
    });
    return out;
}

namespace {

// At least 64 cells can be walked from here. tried keeps the cells of the pockets already looked at.
bool roomy(const std::function<bool(int, int)>& walkable, std::set<Grid>& tried, Grid from) {
    constexpr size_t kRoom = 64;
    if (tried.count(from) || !walkable(from.first, from.second)) return false;
    std::vector<Grid> area{from};
    tried.insert(from);
    for (size_t i = 0; i < area.size() && area.size() < kRoom; ++i) {
        const Grid c = area[i];
        for (const Grid n : {Grid{c.first + 1, c.second}, Grid{c.first - 1, c.second}, Grid{c.first, c.second + 1},
                             Grid{c.first, c.second - 1}})
            if (!tried.count(n) && walkable(n.first, n.second)) tried.insert(n), area.push_back(n);
    }
    return area.size() >= kRoom;
}

}  // namespace

bool free_spot(const std::function<bool(int, int)>& walkable, int& x, int& y, int radius) {
    std::set<Grid> tried;
    for (int r = 0; r <= radius; ++r)
        for (int dy = -r; dy <= r; ++dy)
            for (int dx = -r; dx <= r; dx += (dy == -r || dy == r || r == 0) ? 1 : 2 * r)
                if (roomy(walkable, tried, {x + dx, y + dy})) {
                    x += dx, y += dy;
                    return true;
                }
    return false;
}

}  // namespace sacred::flow
