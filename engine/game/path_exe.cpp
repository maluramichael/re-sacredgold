#include "game/path_exe.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

#include "game/terrain.h"

namespace sacred::game {
namespace {

// Raster der Suche (0xABA8F8): Wert je Zelle des Fensters und Stockwerksnummer. 0 unberührt, 1 begehbar geprüft,
// 2 zu, darüber der Wert einer erreichten Zelle (Start 15000, je Schritt die Kosten abgezogen, 0x4F8C3C).
constexpr int kOpen = 1;
constexpr int kClosed = 2;
constexpr int kReachedAbove = 10;
constexpr int kStartValue = 15000;
constexpr size_t kMaxRecords = 190;  // 0x4FA27E: längster Rückweg

// Seitennachbarn in der Reihenfolge der Tabelle 0x890F70.
constexpr int kStepX[4] = {0, 1, 0, -1};
constexpr int kStepY[4] = {-1, 0, 1, 0};

int sign_up(int v) {
    return v >= 0 ? 1 : -1;  // 0x4FAEC3: auch 0 zählt als +1
}

struct Grid {
    int w, half, floors;
    bool flying;
    CellPos start;
    std::vector<int> value;
    std::vector<int> change_from;  // Zelle, von der ein Wechsel der Ebene hierher führte, sonst -1

    Grid(const CellPos& s, const PathOptions& opt)
        : w(opt.window),
          half(opt.window / 2),
          floors(opt.max_floors),
          flying(opt.flying),
          start(s),
          value(size_t(opt.window) * size_t(opt.window) * size_t(opt.max_floors), 0),
          change_from(value.size(), -1) {}

    int index(int x, int y, int floor) const {
        const int lx = x - start.x + half, ly = y - start.y + half;
        if (lx < 0 || ly < 0 || lx >= w || ly >= w || floor < 0 || floor >= floors) return -1;
        return (floor * w + ly) * w + lx;
    }
    CellPos cell(int idx) const {
        CellPos c;
        c.x = start.x - half + idx % w;
        c.y = start.y - half + (idx / w) % w;
        c.floor = idx / (w * w);
        return c;
    }
};

// Wechsel der Ebene auf dieser Zelle (0x4F87C0): Treppen, Eingang vom Boden, Ausgang vom Erdgeschoss. Teleporter
// (Halbbyte 3) fehlen.
bool is_change(Terrain& t, int x, int y, int floor) {
    const Cell* c = t.level_cell(x, y, floor);
    if (!c) return false;
    const int nib = c->ground & 0x0F;
    return (nib >= 5 && nib <= 8) || (nib == 9 && floor == 0) || (nib == 10 && floor == 1);
}

// 0x4FAA60: jede noch unberührte Zelle im Quadrat um (cx, cy), die kein Wechsel der Ebene ist, prüfen und markieren.
// false, wenn eine dabei geprüfte zu ist; früher markierte zählen nicht. off versetzt die geprüfte Zelle gegen die
// markierte (Fehler der Exe bei den Ecken, siehe straight_test).
bool square(Terrain& t, Grid& g, int cx, int cy, int radius, int off_x = 0, int off_y = 0) {
    bool ok = true;
    const int floor = g.start.floor;
    for (int dx = -radius; dx <= radius; ++dx)
        for (int dy = -radius; dy <= radius; ++dy) {
            const int i = g.index(cx + dx, cy + dy, floor);
            if (i < 0 || g.value[size_t(i)] != 0) continue;
            const int tx = cx + dx + off_x, ty = cy + dy + off_y;
            if (is_change(t, tx, ty, floor)) continue;
            if (t.passable(tx, ty, floor, g.flying)) {
                g.value[size_t(i)] = kOpen;
            } else {
                g.value[size_t(i)] = kClosed;
                ok = false;
            }
        }
    return ok;
}

// Schritte der Linie von 0x4FABE0 (und 0x4FCC80): ein Schritt entlang x, solange der Fehler unter |dx| liegt, und
// einer entlang y mit ihm, sobald er |dx| erreicht, sonst allein entlang y.
struct Line {
    int x, y, err, adx, ady, sx, sy, n;
    Line(const CellPos& from, const CellPos& to)
        : x(from.x),
          y(from.y),
          err(0),
          adx(std::abs(to.x - from.x)),
          ady(std::abs(to.y - from.y)),
          sx(sign_up(to.x - from.x)),
          sy(sign_up(to.y - from.y)),
          n((std::max)(adx, ady)) {
        err = n / 2;
    }
    void step() {
        if (err < adx) {
            err += ady;
            x += sx;
            if (err < adx) return;
        }
        err -= adx;
        y += sy;
    }
};

// Die gerade Linie von 0x4FABE0 samt den Marken, die sie für die Suche hinterlässt. true: der Weg ist gerade.
bool straight_test(Terrain& t, Grid& g, const CellPos& goal, const PathOptions& opt, std::vector<CellPos>* cells) {
    const CellPos& s = g.start;
    Line line(s, goal);
    int prev_x = s.x, prev_y = s.y;
    int count = 0, steps = 0;
    while (true) {
        if (prev_x == goal.x && prev_y == goal.y) return false;  // nur bei Start = Ziel erreichbar
        line.step();
        if ((line.x != prev_x && line.y != prev_y) || count == 0) {
            // Schrägschritt (und der erste): die beiden Eckzellen. Die Rasterlage der Ecken rechnet die Exe immer wie
            // bei einem Schrägschritt (0x4FB025, 0x4FB051): ist der erste Schritt gerade, landet das Ergebnis der
            // zweiten Ecke eine Zelle daneben, und eine geschlossene Zelle gilt als offen.
            const int off_x = prev_x - (line.x - line.sx), off_y = prev_y - (line.y - line.sy);
            if (!square(t, g, line.x, line.y - line.sy, opt.radius, 0, off_y) ||
                !square(t, g, line.x - line.sx, line.y, opt.radius, off_x, 0)) {
                // Die Exe nimmt immer einen Schrägschritt zurück, auch nach einem geraden (0x4FB178, 0x4FB1A8).
                line.x -= line.sx;
                line.y -= line.sy;
                line.err += line.adx - line.ady;
                break;
            }
            ++count;
        }
        prev_x = line.x;
        prev_y = line.y;
        if (!opt.try_straight) break;  // letztes Argument von 0x4FABE0: die Linie scheitert beim ersten Schritt
        if (!square(t, g, line.x, line.y, opt.radius) || !t.passable(line.x, line.y, s.floor, opt.flying)) break;
        ++count;
        ++steps;
        if (cells) cells->push_back(CellPos{line.x, line.y, s.floor});
        // Länger als 5 und zu zwei Dritteln frei gilt als gerade (0x4FB125).
        if (steps >= line.n || (count > 5 && count >= 2 * line.n / 3)) {
            while (cells && steps < line.n) {
                line.step();
                ++steps;
                cells->push_back(CellPos{line.x, line.y, s.floor});
            }
            return true;
        }
    }
    // Gescheitert unter dem Zählstand 4: weiter die Linie entlang, je Zelle ihr 3 x 3, höchstens bis zum Ziel
    // (0x4FB1EC bis 0x4FB280).
    while (count < 4 && !(prev_x == goal.x && prev_y == goal.y && s.floor == goal.floor)) {
        line.step();
        ++count;
        prev_x = line.x;
        prev_y = line.y;
        square(t, g, line.x, line.y, 1);
    }
    square(t, g, s.x, s.y, 2);  // 5 x 5 um den Läufer (0x4FB285)
    return false;
}

// Prüfung eines Schritts in der Suche: bei breiten Läufern auch die Ecken im Abstand radius (0x4F977C).
bool passable(Terrain& t, int x, int y, int floor, const PathOptions& opt) {
    const int radius = opt.radius;
    if (!t.passable(x, y, floor, opt.flying)) return false;
    for (int dx = -radius; dx <= radius; ++dx)
        for (int dy = -radius; dy <= radius; ++dy)
            if (dx && dy && !t.passable(x + dx, y + dy, floor, opt.flying)) return false;
    return true;
}

// Richtung (Platz in 0x890F70) entlang der längeren Achse zum Ziel, bei Gleichstand y (0x4F8D09).
int toward(const CellPos& c, const CellPos& goal) {
    const int dx = goal.x - c.x, dy = goal.y - c.y;
    if (dy > 0 && dy >= std::abs(dx)) return 2;
    if (dy < 0 && -dy >= std::abs(dx)) return 0;
    return c.x >= goal.x ? 3 : 1;
}

struct Pending {
    int idx;
    int delay;
};

enum class Result { None, Found, Beside };

// 0x4F8AF0: zwei Listen im Wechsel, ein Eintrag wird bearbeitet, wenn seine Verzögerung (die Kosten) abgelaufen ist.
Result search(Terrain& t, Grid& g, const CellPos& goal, const PathOptions& opt, int& end, int& reached) {
    const CellPos start = g.start;
    // Ziel der Suche (0x4F8560).
    bool near_end = false;
    const int goal_idx = g.index(goal.x, goal.y, goal.floor);
    if (t.passable(goal.x, goal.y, goal.floor, opt.flying)) {
        if (goal_idx >= 0) g.value[size_t(goal_idx)] = kOpen;
    } else {
        static const int kOff[8][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}, {-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        bool any = false;
        for (const auto& o : kOff) {
            const int x = goal.x + o[0], y = goal.y + o[1];
            if (x == start.x && y == start.y) return Result::Beside;
            const int i = g.index(x, y, goal.floor);
            const bool ok = t.passable(x, y, goal.floor, opt.flying);
            if (i >= 0) g.value[size_t(i)] = ok ? kOpen : kClosed;
            any = any || ok;
        }
        if (!any && goal_idx >= 0) g.value[size_t(goal_idx)] = kOpen;
        near_end = true;
    }
    const bool same_floor = start.floor == goal.floor;  // sonst Eingänge, Ausgänge, Treppen (0x4F8E48)
    const int s_idx = g.index(start.x, start.y, start.floor);
    if (s_idx < 0) return Result::None;
    g.value[size_t(s_idx)] = kStartValue;
    const size_t cap = size_t(opt.list_limit);
    std::vector<Pending> cur{{s_idx, 0}}, next;
    while (!cur.empty()) {
        next.clear();
        for (const Pending& e : cur) {
            if (e.delay > 0) {
                if (next.size() < cap) next.push_back({e.idx, e.delay - 1});  // darüber entfällt der Wartende
                continue;
            }
            const CellPos c = g.cell(e.idx);
            const int value = g.value[size_t(e.idx)];
            const int ahead = toward(c, goal);
            for (int k = 0; k < 4; ++k) {
                CellPos n{c.x + kStepX[k], c.y + kStepY[k], c.floor};
                int ni = g.index(n.x, n.y, n.floor);
                if (ni < 0) continue;
                bool changed = false;
                if (g.value[size_t(ni)] == 0) {
                    if (!passable(t, n.x, n.y, n.floor, opt)) {
                        g.value[size_t(ni)] = kClosed;
                        continue;
                    }
                    g.value[size_t(ni)] = kOpen;
                }
                if (!same_floor && g.value[size_t(ni)] != kClosed && is_change(t, n.x, n.y, n.floor)) {
                    bool stairs = false;
                    const LevelChange lc = t.enter_cell(n.x, n.y, n.floor, stairs);
                    if (lc.changed) {
                        const CellPos d{n.x + lc.dx, n.y + lc.dy, lc.floor};
                        const int di = g.index(d.x, d.y, d.floor);
                        // Zu, wenn er auf die Ausgangsebene führt, vom Ziel weg oder auf eine erreichte Zelle.
                        if (di < 0 || d.floor == c.floor || d.floor == start.floor || g.value[size_t(di)] > kClosed ||
                            std::abs(d.floor - goal.floor) > std::abs(c.floor - goal.floor)) {
                            g.value[size_t(ni)] = kClosed;
                            continue;
                        }
                        n = d;
                        ni = di;
                        g.value[size_t(ni)] = kOpen;
                        changed = true;
                    }
                }
                const int cost = k == ahead ? 1 : (k == (ahead ^ 2) ? 6 : 3);
                const int old = g.value[size_t(ni)];
                if (!(old == kOpen || (old > kReachedAbove && value - cost > old))) continue;
                g.value[size_t(ni)] = value - cost;
                g.change_from[size_t(ni)] = changed ? e.idx : -1;
                ++reached;
                if (next.size() >= cap) return Result::None;
                next.push_back({ni, cost});
                if (n.floor == goal.floor &&
                    ((n.x == goal.x && n.y == goal.y) ||
                     (near_end && std::abs(n.x - goal.x) <= 1 && std::abs(n.y - goal.y) <= 1))) {
                    end = ni;
                    return Result::Found;
                }
            }
        }
        cur.swap(next);
    }
    return Result::None;
}

struct Record {
    int idx;
    int dir;      // 0..3 Rückschritt vom Datensatz davor (näher am Ende) hierher, 4..7 schräg, 8 das Ende
    bool change;  // über einen Wechsel der Ebene
};

// 0x4F9F20: vom Ende zum Start je über den Seitennachbarn mit dem größten Anstieg des Werts, dann L-Ecken vom Start
// her zu Schrägschritten, wo die andere Ecke der Raute erreicht ist.
bool way_back(const Grid& g, int end, std::vector<CellPos>& out) {
    const int s_idx = g.index(g.start.x, g.start.y, g.start.floor);
    std::vector<Record> rec{{end, 8, false}};
    int cur = end;
    while (cur != s_idx) {
        if (rec.size() >= kMaxRecords) return false;
        if (g.change_from[size_t(cur)] >= 0) {
            rec.back().change = true;
            cur = g.change_from[size_t(cur)];
            rec.push_back({cur, 8, false});
            continue;
        }
        const CellPos c = g.cell(cur);
        const int value = g.value[size_t(cur)];
        int best = -1, best_dir = 8, rise = 0;
        for (int k = 0; k < 4; ++k) {
            const int ni = g.index(c.x + kStepX[k], c.y + kStepY[k], c.floor);
            if (ni < 0) continue;
            const int v = g.value[size_t(ni)];
            if (v <= kReachedAbove || v <= value || v - value <= rise) continue;
            rise = v - value;
            best = ni;
            best_dir = k;
        }
        if (best < 0) return false;
        cur = best;
        rec.push_back({cur, best_dir, false});
    }
    for (size_t i = rec.size() - 1; i >= 1; --i) {
        const Record& a = rec[i];      // näher am Start
        const Record& b = rec[i - 1];  // die Ecke
        if (a.change || b.change || a.dir > 3 || b.dir > 3 || ((a.dir ^ b.dir) & 1) == 0) continue;
        const CellPos from = g.cell(a.idx);
        const int other = g.index(from.x - kStepX[b.dir], from.y - kStepY[b.dir], from.floor);
        if (other < 0 || g.value[size_t(other)] <= kReachedAbove) continue;
        rec[i - 1] = {a.idx, 4, false};  // der Datensatz näher am Start bleibt, die Ecke entfällt
        rec.erase(rec.begin() + std::ptrdiff_t(i));
    }
    out.clear();
    for (size_t i = rec.size() - 1; i-- > 0;) out.push_back(g.cell(rec[i].idx));
    return true;
}

}  // namespace

void exe_find_way(Terrain& t, const CellPos& start, const CellPos& goal_cell, const CellPos& goal_in,
                  const PathOptions& opt, Path& p) {
    CellPos goal = goal_cell;
    if (goal.floor < 0) goal.floor = start.floor;
    Grid g(start, opt);
    if (straight_test(t, g, goal, opt, &p.cells)) {
        p.found = true;
        p.straight = true;
        return;
    }
    p.cells.clear();
    int end = -1;
    const Result r = search(t, g, goal, opt, end, p.expanded);
    if (r == Result::Beside) {
        p.found = true;
        p.goal = start;
        return;
    }
    if (r == Result::Found && way_back(g, end, p.cells)) {
        p.found = true;
        p.cost = kStartValue - g.value[size_t(end)];
        p.goal = p.cells.empty() ? start : p.cells.back();
        return;
    }
    // Ohne Weg (0x4FB44A): die Linie zum übergebenen Ziel, höchstens 14 geprüfte Zellen, jede einzeln auf der Ebene
    // des Läufers, dann die Suche zur letzten, die passierte.
    p.cells.clear();
    Line line(start, goal_in);
    CellPos last = start;
    for (int i = 0; i < line.n; ++i) {
        line.step();
        if ((line.x == goal_in.x && line.y == goal_in.y) || i + 1 == 15) break;  // beide ungeprüft
        if (!t.passable(line.x, line.y, start.floor, opt.flying)) break;
        last = CellPos{line.x, line.y, start.floor};
    }
    if (last.x == start.x && last.y == start.y) return;
    Grid fresh(start, opt);
    PathOptions narrow = opt;
    narrow.radius = 0;  // die Suche ohne Weg ist für alle die schmale (0x4FB698)
    if (search(t, fresh, last, narrow, end, p.expanded) != Result::Found || !way_back(fresh, end, p.cells)) return;
    p.found = true;
    p.partial = true;
    p.goal = last;
    p.cost = kStartValue - fresh.value[size_t(end)];
}

}  // namespace sacred::game
