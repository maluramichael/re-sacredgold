#include "flow/autopilot_march.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <queue>
#include <unordered_map>

#include "game/sector_store.h"
#include "game/session.h"
#include "game/terrain.h"
#include "interact/interaction.h"
#include "script/netscript.h"
#include "script/script_tree.h"

namespace sacred::flow {
namespace {

constexpr int kFloors = 4;
constexpr int kBlock = 64;  // Zellen je Block, wie ein Sektor
constexpr size_t kMaxExpanded = 6000000;
// A way across the map touches hundreds of sectors, half a megabyte each: without a limit one search took 350 MB.
constexpr size_t kMaxSectors = 96;
constexpr int kNearWall = 8;           // Aufschlag neben Hindernissen: dort bleibt man beim Klicken leicht hängen
constexpr int kAvoid = 400;            // Aufschlag auf Zellen, an denen er schon hing
constexpr int kTeleportCost = 100000;  // Teleporter nur, wenn es sonst keinen Weg gibt oder das Ziel darin liegt
constexpr int kFoeCost = 30;           // for each enemy that near
constexpr int kFoeMost = 240;          // together at most
constexpr uint16_t kOpTeleport = 46;

struct Node {
    int32_t g = -1;
    int32_t parent = -1;
    uint8_t closed = 0;
    uint8_t walk = 0;  // 0 ungeprüft, 1 begehbar, 2 nicht
};

// Knoten blockweise, erst beim ersten Zugriff. Schlüssel eines Knotens: Block und Stelle im Block.
class Grid {
public:
    explicit Grid(game::Terrain& t) : t_(t) {}

    // -1 außerhalb der Karte oder der Stockwerke.
    int32_t key(int x, int y, int floor) {
        if (x < 0 || y < 0 || x >= game::kWorldCells || y >= game::kWorldCells || floor < 0 || floor >= kFloors)
            return -1;
        const int block = (floor * 100 + y / kBlock) * 100 + x / kBlock;
        const auto it = index_.find(block);
        int32_t n;
        if (it != index_.end()) {
            n = it->second;
        } else {
            n = int32_t(blocks_.size());
            index_.emplace(block, n);
            blocks_.emplace_back(new Node[kBlock * kBlock]);
            ids_.push_back(block);
        }
        return n * kBlock * kBlock + (y % kBlock) * kBlock + x % kBlock;
    }
    Node& at(int32_t k) { return blocks_[size_t(k / (kBlock * kBlock))][k % (kBlock * kBlock)]; }
    game::CellPos pos(int32_t k) const {
        const int block = ids_[size_t(k / (kBlock * kBlock))];
        const int cell = k % (kBlock * kBlock);
        game::CellPos c;
        c.floor = block / 10000;
        c.y = (block / 100 % 100) * kBlock + cell / kBlock;
        c.x = (block % 100) * kBlock + cell % kBlock;
        return c;
    }
    bool walkable(int x, int y, int floor) {
        const int32_t k = key(x, y, floor);
        if (k < 0) return false;
        Node& n = at(k);
        if (!n.walk) n.walk = t_.walkable(x, y, floor) ? 1 : 2;
        return n.walk == 1;
    }

private:
    game::Terrain& t_;
    std::map<int, int32_t> index_;
    std::vector<std::unique_ptr<Node[]>> blocks_;
    std::vector<int> ids_;
};

bool is_stair(const Cell* c) {
    if (!c) return false;
    const int nib = c->ground & 0x0F;
    return nib >= 5 && nib <= 8;
}

int cell_key(int x, int y, int floor) {
    return (floor * game::kWorldCells + y) * game::kWorldCells + x;
}

// What the cells around the enemies cost on top.
std::unordered_map<int, int> danger(const std::vector<game::CellPos>& foes, int reach) {
    std::unordered_map<int, int> out;
    for (const game::CellPos& f : foes)
        for (int dy = -reach; dy <= reach; ++dy)
            for (int dx = -reach; dx <= reach; ++dx) {
                if (dx * dx + dy * dy > reach * reach) continue;
                int& cost = out[cell_key(f.x + dx, f.y + dy, f.floor)];
                cost = (std::min)(kFoeMost, cost + kFoeCost);
            }
    return out;
}

int octile(int dx, int dy) {
    dx = std::abs(dx);
    dy = std::abs(dy);
    return 10 * (std::max)(dx, dy) + 4 * (std::min)(dx, dy);
}

}  // namespace

MarchDoors::MarchDoors(const game::GameSession& s, const interact::Interaction& in)
    : s_(s), in_(in), base_(&in.triggers()) {
    for (const game::WorldObject& o : s.population().objects()) {
        if (o.gone || o.trigger.empty()) continue;
        const interact::ScriptTrigger* t = in.triggers().find(o.trigger);
        if (!t || t->open() || t->barred()) continue;
        // Nur Türen (Kategorie 10) bewegt ein Klick; Truhen patchen ihre Zellen auch (game/terrain.h).
        if (const_cast<game::GameSession&>(s).types().get(o.type).category != 10) continue;
        for (const game::CellPos& c : t->cells) openable_[{c.x, c.y}] = o.id;
    }
}

bool MarchDoors::teleports(const game::CellPos& c) const {
    const interact::TriggerBox* box = in_.triggers().box_at(c.x, c.y, c.floor);
    if (!box) return false;
    const auto known = teleport_names_.find(box->name);
    if (known != teleport_names_.end()) return known->second;
    // Dieselben Funktionen wie Interaction::fire_box.
    const script::ScriptTree& tree = s_.tree();
    std::vector<int> list;
    if (const std::vector<int>* fs = in_.triggers().functions(box->name))
        list = *fs;
    else
        list.push_back(tree.vectoren().find_function("OMO-1" + box->name));
    bool found = false;
    for (const int f : list) {
        if (f <= 0 || size_t(f) >= tree.vectoren().functions.size()) continue;
        const script::FunctionBlock& block = tree.vectoren().functions[size_t(f)];
        const ByteView code = tree.funk();
        if (block.offset < 0 || block.length < 0 || size_t(block.offset) + size_t(block.length) > code.size) continue;
        script::for_each_record({code.data + block.offset, size_t(block.length)},
                                [&found](const script::Record& r) { found |= r.op == kOpTeleport && !r.find(0x01); });
    }
    return teleport_names_[box->name] = found;
}

bool MarchDoors::portal_near(const game::CellPos& c, int reach, game::CellPos& out) const {
    int best = reach + 1;
    for (int dy = -reach; dy <= reach; ++dy)
        for (int dx = -reach; dx <= reach; ++dx) {
            const int d = (std::max)(std::abs(dx), std::abs(dy));
            const game::CellPos at{c.x + dx, c.y + dy, c.floor};
            if (d < best && teleports(at)) best = d, out = at;
        }
    return best <= reach;
}

bool MarchDoors::same_box(const game::CellPos& c, int x, int y) const {
    const interact::TriggerBox* a = in_.triggers().box_at(c.x, c.y, c.floor);
    const interact::TriggerBox* b = in_.triggers().box_at(x, y, c.floor);
    return a && b && a->name == b->name;
}

int MarchDoors::door_state(int cx, int cy, int floor) const {
    const int state = base_->door_state(cx, cy, floor);
    return state == 0 && openable_.count({cx, cy}) ? 1 : state;
}

uint32_t MarchDoors::closed_door(int cx, int cy) const {
    const auto it = openable_.find({cx, cy});
    return it != openable_.end() && base_->door_state(cx, cy, 0) == 0 ? it->second : 0;
}

MarchPlan plan_march(const Vfs& vfs, const MarchDoors* doors, const game::CellPos& start, int goal_x, int goal_y,
                     int radius, const std::set<int>& avoid, int goal_floor, const std::vector<game::CellPos>& foes,
                     int foe_reach) {
    MarchPlan out;
    out.end = start;
    game::SectorStore store(vfs, kMaxSectors);
    game::Terrain terrain(store);
    terrain.set_door_query(doors);
    Grid grid(terrain);
    const std::unordered_map<int, int> near_foes = danger(foes, foe_reach);

    const int32_t first = grid.key(start.x, start.y, start.floor);
    if (first < 0) return out;
    using Item = std::pair<int, int32_t>;  // (f, Knoten), kleinstes f zuerst
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
    grid.at(first).g = 0;
    open.push({octile(goal_x - start.x, goal_y - start.y), first});
    int32_t best = first, reached = -1;
    int best_h = octile(goal_x - start.x, goal_y - start.y);
    static const int kDx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
    static const int kDy[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    while (!open.empty() && out.expanded < kMaxExpanded) {
        const int32_t cur = open.top().second;
        open.pop();
        if (grid.at(cur).closed) continue;
        grid.at(cur).closed = 1;
        ++out.expanded;
        out.most_sectors = (std::max)(out.most_sectors, store.size());
        store.tick();
        store.trim(0, 0, -1, -1);  // no sector is pinned
        const game::CellPos c = grid.pos(cur);
        const int h = octile(goal_x - c.x, goal_y - c.y);
        if (h < best_h) best_h = h, best = cur;
        if ((std::max)(std::abs(goal_x - c.x), std::abs(goal_y - c.y)) <= radius &&
            (goal_floor < 0 || c.floor == goal_floor)) {
            reached = cur;
            break;
        }
        const int base = grid.at(cur).g;
        const bool stairs_here = is_stair(terrain.level_cell(c.x, c.y, c.floor));
        for (int k = 0; k < 8; ++k) {
            const int nx = c.x + kDx[k], ny = c.y + kDy[k];
            if (k >= 4 && (!grid.walkable(nx, c.y, c.floor) || !grid.walkable(c.x, ny, c.floor))) continue;
            if (!grid.walkable(nx, ny, c.floor)) continue;
            bool stairs = stairs_here;
            const game::LevelChange lc = terrain.enter_cell(nx, ny, c.floor, stairs);
            const int32_t next = grid.key(nx + lc.dx, ny + lc.dy, lc.floor);
            if (next < 0 || grid.at(next).closed) continue;
            int cost = k >= 4 ? 14 : 10;
            for (int w = 0; w < 4; ++w)
                if (!grid.walkable(nx + 2 * kDx[w], ny + 2 * kDy[w], lc.floor)) {
                    cost += kNearWall;
                    break;
                }
            if (!avoid.empty() && avoid.count(ny * game::kWorldCells + nx)) cost += kAvoid;
            if (!near_foes.empty()) {
                const auto foe = near_foes.find(cell_key(nx, ny, lc.floor));
                if (foe != near_foes.end()) cost += foe->second;
            }
            const game::CellPos to{nx + lc.dx, ny + lc.dy, lc.floor};
            if (doors && doors->teleports(to) && !doors->same_box(to, goal_x, goal_y)) cost += kTeleportCost;
            const int g = base + cost;
            if (grid.at(next).g >= 0 && grid.at(next).g <= g) continue;
            grid.at(next).g = g;
            grid.at(next).parent = cur;
            open.push({g + octile(goal_x - nx, goal_y - ny), next});
        }
    }
    out.sector_loads = store.sync_loads();
    out.reached = reached >= 0;
    const int32_t end = out.reached ? reached : best;
    for (int32_t i = end; i != first && i >= 0; i = grid.at(i).parent) out.cells.push_back(grid.pos(i));
    std::reverse(out.cells.begin(), out.cells.end());
    out.end = grid.pos(end);
    return out;
}

std::vector<std::string> march_map(game::GameSession& s, int cx, int cy) {
    std::vector<std::string> out;
    const game::Hero& h = s.game().hero();
    const game::DoorQuery* doors = s.terrain().door_query();
    for (int floor = 0; floor < 2; ++floor)
        for (int y = cy - 14; y <= cy + 14; ++y) {
            char head[16];
            std::snprintf(head, sizeof(head), "E%d %4d ", floor, y);
            std::string row = head;
            for (int x = cx - 20; x <= cx + 20; ++x) {
                const Cell* c = s.terrain().level_cell(x, y, floor);
                const int nib = c ? c->ground & 0x0F : 0;
                const int door = doors ? doors->door_state(x, y, floor) : -1;
                char ch = game::Terrain::cell_walkable(c) ? '.' : '#';
                if (nib >= 5 && nib <= 10) ch = char('0' + nib % 10);
                if (door == 0) ch = 'D';
                if (door == 1) ch = 'o';
                if (x == cx && y == cy) ch = 'Z';
                if (x == h.cell_x() && y == h.cell_y()) ch = 'H';
                row += ch;
            }
            out.push_back(row);
        }
    return out;
}

}  // namespace sacred::flow
