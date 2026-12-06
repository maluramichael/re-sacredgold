#include "game/path.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <queue>
#include <utility>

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
bool step_to(Terrain& t, const CellPos& from, int nx, int ny, CellPos& out) {
    if (!t.walkable(nx, ny, from.floor)) return false;
    bool stairs = is_stair(t.level_cell(from.x, from.y, from.floor));
    const LevelChange lc = t.enter_cell(nx, ny, from.floor, stairs);
    out.x = nx + lc.dx;
    out.y = ny + lc.dy;
    out.floor = lc.floor;
    return true;
}

int sign(int v) { return v > 0 ? 1 : (v < 0 ? -1 : 0); }

int octile(int dx, int dy) {
    dx = std::abs(dx);
    dy = std::abs(dy);
    return 10 * (std::max)(dx, dy) + 4 * (std::min)(dx, dy);
}

// ---- Suche der Exe (PathOptions::exe_search) ------------------------------------------------------------------------
// Nach OpenSacred docs/re/movement.md "The search (0x4F8AF0)", "The way's goal (0x4F8560)", "With no way". Belegt
// ("confirmed by code"): Fenster 55 x 55 mal Stockwerksnummern, vier Seitennachbarn in der Reihenfolge der Offsets
// (0, -1), (1, 0), (0, 1), (-1, 0), Kosten 1 zum Ziel hin, 3 quer, 6 weg nach der längeren Achse des Knotens zum
// Ziel als Verzögerung in Generationen zweier abwechselnd genommener Listen mit höchstens 1.024 Einträgen (ein
// Eintrag darüber lässt die Suche scheitern, ein wartender, dessen Zelle erreicht wurde, entfällt), Ende beim
// ersten Schritt aufs Ziel, Ebenenwechsel nur, wo die Ebene des Läufers von der des Ziels abweicht, Rückweg mit
// Schrägschritten an L-Ecken, ohne Weg die Linie bis 14 Zellen und die Suche zur letzten Zelle, die passierte.
// Vermutet (die Quelle lässt es offen):
//   - Eine Zelle gilt als erreicht, wenn ihr Eintrag abläuft (Ankunft), nicht beim Einreihen; so ist die Ankunft
//     die kleinste Summe der Kosten (Dijkstra in Generationen). Der Rückweg folgt den Verweisen auf den Vorgänger,
//     nicht dem "Nachbarn des größten Anstiegs des Werts".
//   - Längere Achse bei Gleichstand: x. Kosten "quer" auch für den Schritt auf der kürzeren Achse zum Ziel hin.
//   - Ein Ziel, das die Prüfung eines Schritts nicht zulässt (0x4F8560, Byte 0xAD3BA5), endet die Suche an der
//     ersten erreichten Zelle im Abstand 1 je Achse auf der Ebene des Ziels; bei begehbarem Ziel nur das Ziel selbst.
//   - Wechsel der Ebene nach Terrain::enter_cell (Eingang, Ausgang, Treppen; Teleporter fehlen); geschlossen, wenn
//     er auf die Startebene des Läufers führt oder sich von der Ebene des Ziels entfernt.
//   - L-Ecke A, B, C wird zum Schrägschritt A, C, wenn die andere Ecke der Raute von der Suche erreicht wurde.
//   - Die Linie ohne Weg läuft wie straight_line (Schritte der Linie 0x4FCC80), prüft jede Zelle einzeln und zieht
//     die Richtung zum Ziel, wie es übergeben wurde (nicht zum Teilziel); das Ziel selbst und der 15. Schritt
//     werden nicht geprüft.
struct ExeEntry {
    int idx;     // Zelle (Ebene, Zeile, Spalte im Fenster)
    int from;    // Vorgänger
    int arrive;  // Generation, in der die Zelle erreicht ist
};

struct ExeResult {
    std::vector<CellPos> cells;
    int cost = -1;
    int reached = 0;
};

int exe_step_cost(const CellPos& c, const CellPos& goal, int sx, int sy) {
    const int dx = goal.x - c.x, dy = goal.y - c.y;
    const bool x_long = std::abs(dx) >= std::abs(dy);
    if (x_long) {
        if (sy != 0) return 3;
        return (dx == 0 || sign(dx) == sx) ? 1 : 6;
    }
    if (sx != 0) return 3;
    return sign(dy) == sy ? 1 : 6;
}

bool exe_search(Terrain& t, const CellPos& start, const CellPos& goal, int target_floor, bool near_end,
                const PathOptions& opt, ExeResult& r) {
    const int W = opt.window, half = W / 2, F = opt.max_floors;
    const int ox = start.x - half, oy = start.y - half;
    const size_t total = size_t(W) * size_t(W) * size_t(F);
    std::vector<int> link(total, -1), best(total, 0x7FFFFFFF);
    std::vector<char> reached(total, 0);
    auto index = [&](int x, int y, int floor) -> int {
        const int lx = x - ox, ly = y - oy;
        if (lx < 0 || ly < 0 || lx >= W || ly >= W || floor < 0 || floor >= F) return -1;
        return (floor * W + ly) * W + lx;
    };
    auto pos = [&](int idx) {
        CellPos c;
        c.x = ox + idx % W;
        c.y = oy + (idx / W) % W;
        c.floor = idx / (W * W);
        return c;
    };
    const int s_idx = index(start.x, start.y, start.floor);
    if (s_idx < 0) return false;
    const bool same_floor = start.floor == target_floor;  // sonst Eingänge, Ausgänge, Treppen (0x4F87C0)
    const size_t cap = size_t(opt.list_limit);
    static const int kSx[4] = {0, 1, 0, -1};
    static const int kSy[4] = {-1, 0, 1, 0};

    std::vector<ExeEntry> cur, next;
    cur.push_back({s_idx, -1, 0});
    best[size_t(s_idx)] = 0;
    int end = -1;
    for (int g = 0; end < 0 && !cur.empty() && g < 100000; ++g) {
        next.clear();
        for (const ExeEntry& e : cur) {
            if (reached[size_t(e.idx)]) continue;  // wartend und inzwischen erreicht: entfällt
            if (e.arrive > g) {
                if (next.size() >= cap) return false;
                next.push_back(e);
                continue;
            }
            reached[size_t(e.idx)] = 1;
            link[size_t(e.idx)] = e.from;
            ++r.reached;
            const CellPos c = pos(e.idx);
            if (c.floor == target_floor &&
                ((c.x == goal.x && c.y == goal.y) ||
                 (near_end && std::abs(c.x - goal.x) <= 1 && std::abs(c.y - goal.y) <= 1))) {
                end = e.idx;
                r.cost = g;
                break;
            }
            for (int k = 0; k < 4; ++k) {
                const int nx = c.x + kSx[k], ny = c.y + kSy[k];
                CellPos n;
                if (same_floor) {
                    if (!t.walkable(nx, ny, c.floor)) continue;
                    n = CellPos{nx, ny, c.floor};
                } else {
                    if (!step_to(t, c, nx, ny, n)) continue;
                    if (n.floor != c.floor &&
                        (n.floor == start.floor ||
                         std::abs(n.floor - target_floor) > std::abs(c.floor - target_floor)))
                        continue;
                }
                const int ni = index(n.x, n.y, n.floor);
                if (ni < 0 || reached[size_t(ni)]) continue;
                const int arrive = g + exe_step_cost(c, goal, kSx[k], kSy[k]);
                if (arrive >= best[size_t(ni)]) continue;
                if (next.size() >= cap) return false;
                best[size_t(ni)] = arrive;
                next.push_back({ni, e.idx, arrive});
            }
        }
        std::swap(cur, next);
    }
    if (end < 0) return false;

    // Rückweg (0x4F9F20): vom Ende über die Verweise zum Start.
    std::vector<CellPos> seq;
    for (int i = end; i >= 0; i = link[size_t(i)]) seq.push_back(pos(i));
    std::reverse(seq.begin(), seq.end());
    std::vector<CellPos> out;
    out.push_back(seq[0]);
    for (size_t i = 0; i + 1 < seq.size();) {
        if (i + 2 < seq.size()) {
            const CellPos &a = seq[i], &b = seq[i + 1], &c = seq[i + 2];
            const int ux = b.x - a.x, uy = b.y - a.y, vx = c.x - b.x, vy = c.y - b.y;
            if (a.floor == b.floor && b.floor == c.floor && std::abs(ux) + std::abs(uy) == 1 &&
                std::abs(vx) + std::abs(vy) == 1 && ux * vx + uy * vy == 0) {
                const int ai = index(a.x + vx, a.y + vy, a.floor);
                if (ai >= 0 && reached[size_t(ai)]) {  // die andere Ecke wurde erreicht: Schrägschritt
                    out.push_back(c);
                    i += 2;
                    continue;
                }
            }
        }
        out.push_back(seq[i + 1]);
        ++i;
    }
    r.cells.assign(out.begin() + 1, out.end());
    return true;
}

// 0x4FABE0 nach der Linie: erst das Ziel (0x4F8560), ohne Weg die Linie bis 14 Zellen und die Suche zur letzten
// Zelle, die passierte (0x4FB44A).
void exe_find(Terrain& t, const CellPos& start, const CellPos& goal, const CellPos& goal_in,
              const PathOptions& opt, Path& p) {
    const int tf = goal.floor < 0 ? start.floor : goal.floor;
    const bool enterable = t.walkable(goal.x, goal.y, tf);
    ExeResult r;
    if (exe_search(t, start, goal, tf, !enterable, opt, r)) {
        p.found = true;
        p.cells = r.cells;
        p.cost = r.cost;
        p.expanded = r.reached;
        if (!enterable) p.goal = p.cells.empty() ? start : p.cells.back();
        return;
    }
    p.expanded = r.reached;
    // Ohne Weg: die Linie zum übergebenen Ziel, höchstens 14 geprüfte Zellen, jede einzeln auf der Ebene des Läufers.
    const int dx = goal_in.x - start.x, dy = goal_in.y - start.y;
    const int sx = sign(dx), sy = sign(dy), ax = std::abs(dx), ay = std::abs(dy);
    const bool x_major = ax >= ay;
    const int n = x_major ? ax : ay, minor = x_major ? ay : ax;
    int err = n / 2;
    CellPos cur = start, last = start;
    for (int i = 0; i < n; ++i) {
        err -= minor;
        const bool carry = err < 0;
        if (carry) err += n;
        cur.x += x_major ? sx : (carry ? sx : 0);
        cur.y += x_major ? (carry ? sy : 0) : sy;
        if ((cur.x == goal_in.x && cur.y == goal_in.y) || i + 1 == 15) break;  // Ziel und 15. Schritt ungeprüft
        if (!t.walkable(cur.x, cur.y, start.floor)) break;
        last = cur;
    }
    if (last.x == start.x && last.y == start.y) return;  // schon die erste Zelle scheitert: kein Weg
    ExeResult q;
    if (!exe_search(t, start, last, start.floor, false, opt, q)) {
        p.expanded += q.reached;
        return;
    }
    p.found = true;
    p.partial = true;
    p.goal = last;
    p.cells = q.cells;
    p.cost = q.cost;
    p.expanded += q.reached;
}

}  // namespace

bool straight_line(Terrain& t, const CellPos& start, const CellPos& goal, std::vector<CellPos>* cells) {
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
            (!t.walkable(nx, cur.y, cur.floor) || !t.walkable(cur.x, ny, cur.floor)))
            return false;
        CellPos next;
        if (!step_to(t, cur, nx, ny, next)) return false;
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
        // d 1026, k 27) ergibt -18 und nicht -19: im Original-Modus (exe_search) gilt vermutet die Ganzzahldivision, die
        // gegen null abschneidet. Sonst bleibt es beim Abrunden.
        auto along = [&](int span, int k) {
            const double v = double(span) * k / d;
            return int(opt.exe_search ? v : std::floor(v));
        };
        CellPos leg = goal;
        bool found = false;
        for (int k = 27; k >= 2 && !found; --k) {
            leg.x = start.x + along(gdx, k);
            leg.y = start.y + along(gdy, k);
            if (t.walkable(leg.x, leg.y, goal.floor < 0 ? 0 : goal.floor)) found = true;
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
    if (opt.try_straight && straight_line(t, start, goal, &p.cells)) {
        p.found = true;
        p.straight = true;
        return p;
    }
    p.cells.clear();
    if (opt.exe_search) {
        exe_find(t, start, goal, goal_in, opt, p);
        return p;
    }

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
            if (k >= 4 && (!t.walkable(nx, c.y, c.floor) || !t.walkable(c.x, ny, c.floor))) continue;
            CellPos n;
            if (!step_to(t, c, nx, ny, n)) continue;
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
