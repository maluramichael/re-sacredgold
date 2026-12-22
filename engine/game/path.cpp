#include "game/path.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <queue>
#include <utility>

#include "game/path_exe.h"
#include "game/terrain.h"

namespace sacred::game {
namespace {

bool is_stair(const Cell* c) {
    if (!c) return false;
    const int nib = c->ground & 0x0F;
    return nib >= 5 && nib <= 8;
}

// Schritt von from auf die Nachbarzelle (nx, ny): muss auf der Ebene des Läufers begehbar sein (Test eines
// Schritts 0x4F7E10), danach Ebenenwechsel wie beim Laufen.
bool step_to(Terrain& t, const CellPos& from, int nx, int ny, bool flying, CellPos& out) {
    if (!t.passable(nx, ny, from.floor, flying)) return false;
    bool stairs = is_stair(t.level_cell(from.x, from.y, from.floor));
    const LevelChange lc = t.enter_cell(nx, ny, from.floor, stairs);
    out.x = nx + lc.dx;
    out.y = ny + lc.dy;
    out.floor = lc.floor;
    return true;
}

int sign(int v) {
    return v > 0 ? 1 : (v < 0 ? -1 : 0);
}

int octile(int dx, int dy) {
    dx = std::abs(dx);
    dy = std::abs(dy);
    return 10 * (std::max)(dx, dy) + 4 * (std::min)(dx, dy);
}

}  // namespace

int path_radius(int type) {
    switch (type) {
        case 35:
        case 39:
        case 40:
        case 49:
        case 51:
        case 54:
        case 56:
        case 57:
        case 58:
        case 59:
        case 77:
        case 96:
        case 97:
        case 98:
            return 1;
        case 52:
        case 53:
        case 55:
        case 74:
        case 88:
        case 100:
        case 101:
        case 102:
        case 103:
            return 2;
        default:
            return 0;
    }
}

bool straight_line(Terrain& t, const CellPos& start, const CellPos& goal, std::vector<CellPos>* cells) {
    LineOptions opt;
    opt.cells = cells;
    return straight_line(t, start, goal, opt);
}

bool straight_line(Terrain& t, const CellPos& start, const CellPos& goal, const LineOptions& opt) {
    std::vector<CellPos>* cells = opt.cells;
    if (cells) cells->clear();
    CellPos cur = start;
    const int dx = goal.x - start.x, dy = goal.y - start.y;
    const int sx = sign(dx), sy = sign(dy), ax = std::abs(dx), ay = std::abs(dy);
    const bool x_major = ax >= ay;
    const int n = x_major ? ax : ay, minor = x_major ? ay : ax;
    int err = n / 2;
    for (int i = 0; i < n; ++i) {
        int nx = cur.x, ny = cur.y;
        err -= minor;
        const bool carry = err < 0;
        if (carry) err += n;
        if (x_major) {
            nx += sx;
            if (carry) ny += sy;
        } else {
            ny += sy;
            if (carry) nx += sx;
        }
        // Schrägschritt: auch die beiden Zellen an der Ecke (docs/re/movement.md "The way", #981).
        if (nx != cur.x && ny != cur.y &&
            (!t.passable(nx, cur.y, cur.floor, opt.flying) || !t.passable(cur.x, ny, cur.floor, opt.flying)))
            return false;
        CellPos next;
        if (!step_to(t, cur, nx, ny, opt.flying, next)) return false;
        if (next.x != nx || next.y != ny) return false;  // Treppe mit Versatz: keine gerade Linie
        cur = next;
        if (cells) cells->push_back(cur);
    }
    return cur.x == goal.x && cur.y == goal.y && (goal.floor < 0 || cur.floor == goal.floor);
}

Path find_path(Terrain& t, const CellPos& start, const CellPos& goal_in, const PathOptions& opt) {
    Path p;
    CellPos goal = goal_in;
    // Zu weit: Teilziel entlang der Linie (0x4FABE0, #1346).
    const int gdx = goal.x - start.x, gdy = goal.y - start.y;
    if ((std::max)(std::abs(gdx), std::abs(gdy)) > opt.far_limit) {
        const int d = int(std::lround(std::sqrt(double(gdx) * gdx + double(gdy) * gdy))) + 1;
        // Die Quelle schreibt ⌊span * k / d⌋; die Messung #1344 ("Probed": Schritt (+19, -18) bei span (750, -698),
        // d 1026, k 27) ergibt -18 und nicht -19: im Original-Modus (exe_search) gilt vermutet die Ganzzahldivision,
        // die gegen null abschneidet. Sonst bleibt es beim Abrunden.
        auto along = [&](int span, int k) {
            const double v = double(span) * k / d;
            return int(opt.exe_search ? v : std::floor(v));
        };
        CellPos leg = goal;
        bool found = false;
        for (int k = 27; k >= 2 && !found; --k) {
            leg.x = start.x + along(gdx, k);
            leg.y = start.y + along(gdy, k);
            if (t.passable(leg.x, leg.y, goal.floor < 0 ? 0 : goal.floor, opt.flying)) found = true;
        }
        if (!found) {
            leg.x = start.x + along(gdx, 2);
            leg.y = start.y + along(gdy, 2);
        }
        goal = leg;
        p.leg = true;
    }
    p.goal = goal;
    if (goal.x == start.x && goal.y == start.y && (goal.floor < 0 || goal.floor == start.floor)) {
        p.found = true;
        return p;
    }
    if (opt.exe_search) {
        exe_find_way(t, start, goal, goal_in, opt, p);
        return p;
    }
    LineOptions line;
    line.cells = &p.cells;
    line.flying = opt.flying;
    if (opt.try_straight && straight_line(t, start, goal, line)) {
        p.found = true;
        p.straight = true;
        return p;
    }
    p.cells.clear();

    const int W = opt.window, half = W / 2, F = opt.max_floors;
    const int ox = start.x - half, oy = start.y - half;
    const size_t total = size_t(W) * size_t(W) * size_t(F);
    std::vector<int> g(total, -1), parent(total, -1);
    std::vector<char> closed(total, 0);
    auto index = [&](const CellPos& c) -> int {
        const int lx = c.x - ox, ly = c.y - oy;
        if (lx < 0 || ly < 0 || lx >= W || ly >= W || c.floor < 0 || c.floor >= F) return -1;
        return (c.floor * W + ly) * W + lx;
    };
    auto pos = [&](int idx) {
        CellPos c;
        c.x = ox + idx % W;
        c.y = oy + (idx / W) % W;
        c.floor = idx / (W * W);
        return c;
    };
    using Item = std::pair<int, int>;  // (f, idx), kleinstes f zuerst
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
    const int s_idx = index(start);
    if (s_idx < 0) return p;
    g[size_t(s_idx)] = 0;
    open.push({octile(goal.x - start.x, goal.y - start.y), s_idx});
    int best = s_idx, best_h = octile(goal.x - start.x, goal.y - start.y);
    int reached = -1;
    static const int kDx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
    static const int kDy[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    while (!open.empty()) {
        const int cur = open.top().second;
        open.pop();
        if (closed[size_t(cur)]) continue;
        closed[size_t(cur)] = 1;
        ++p.expanded;
        const CellPos c = pos(cur);
        const int h = octile(goal.x - c.x, goal.y - c.y);
        if (h < best_h) {
            best_h = h;
            best = cur;
        }
        if (c.x == goal.x && c.y == goal.y && (goal.floor < 0 || c.floor == goal.floor)) {
            reached = cur;
            break;
        }
        for (int k = 0; k < 8; ++k) {
            const int nx = c.x + kDx[k], ny = c.y + kDy[k];
            if (k >= 4 && (!t.passable(nx, c.y, c.floor, opt.flying) || !t.passable(c.x, ny, c.floor, opt.flying)))
                continue;
            CellPos n;
            if (!step_to(t, c, nx, ny, opt.flying, n)) continue;
            const int ni = index(n);
            if (ni < 0 || closed[size_t(ni)]) continue;
            const int ng = g[size_t(cur)] + (k >= 4 ? 14 : 10);
            if (g[size_t(ni)] >= 0 && g[size_t(ni)] <= ng) continue;
            g[size_t(ni)] = ng;
            parent[size_t(ni)] = cur;
            open.push({ng + octile(goal.x - n.x, goal.y - n.y), ni});
        }
    }
    int end = reached;
    if (end < 0) {
        if (best == s_idx) return p;  // nicht einen Schritt näher
        end = best;
        p.partial = true;
    }
    for (int i = end; i != s_idx && i >= 0; i = parent[size_t(i)]) p.cells.push_back(pos(i));
    std::reverse(p.cells.begin(), p.cells.end());
    p.found = true;
    if (p.partial) p.goal = pos(end);
    return p;
}

}  // namespace sacred::game
