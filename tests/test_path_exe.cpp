// Wegsuche der Exe (path.h, PathOptions::exe_search; 0x4F8AF0, 0x4F9F20, 0x4FB44A) gegen die echten Spieldaten
// (GOG 2.28): Kosten und Länge auf freiem Feld gegen eine zweite, unabhängige Dijkstra-Rechnung, Weg durch die Lücke
// eines Zauns, Teilweg ohne Weg, Vergleich der A*-Suche vor und nach der Änderung, Messwerte aus OpenSacred
// docs/re/movement.md ("Seen"/"Probed"). Zahlen und Annahmen: docs/module-game.md "Wegsuche des Originals".
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <queue>
#include <string>
#include <utility>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "game/path.h"
#include "game/terrain.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::string fmt(const char* f, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, f);
    std::vsnprintf(buf, sizeof(buf), f, ap);
    va_end(ap);
    return buf;
}

int sgn(int v) {
    return v > 0 ? 1 : (v < 0 ? -1 : 0);
}

// Jeder Schritt führt auf eine Nachbarzelle (auch schräg), jede Zelle ist auf ihrer Ebene begehbar, ein Schrägschritt
// hat begehbare Eckzellen.
bool valid_way(game::Terrain& t, const game::CellPos& start, const game::Path& p) {
    game::CellPos cur = start;
    for (const game::CellPos& c : p.cells) {
        if (cur.floor == c.floor) {
            if (std::abs(c.x - cur.x) > 1 || std::abs(c.y - cur.y) > 1 || (c.x == cur.x && c.y == cur.y)) return false;
            if (!t.walkable(c.x, c.y, c.floor)) return false;
            if (c.x != cur.x && c.y != cur.y &&
                (!t.walkable(c.x, cur.y, cur.floor) || !t.walkable(cur.x, c.y, cur.floor)))
                return false;
        }
        cur = c;
    }
    return true;
}

// Kosten des Schritts (sx, sy) vom Knoten n zum Ziel g: 1 zum Ziel hin, 3 quer, 6 weg nach der längeren Achse (x bei
// Gleichstand), aus docs/re/movement.md "The search (0x4F8AF0)".
int ref_cost_of_step(int nx, int ny, int gx, int gy, int sx, int sy) {
    const bool xlong = std::abs(gx - nx) >= std::abs(gy - ny);
    const int along = xlong ? sx : sy;
    const int toward = xlong ? sgn(gx - nx) : sgn(gy - ny);
    if (along == 0) return 3;
    return (toward == 0 || along == toward) ? 1 : 6;
}

// Zweite Rechnung: Dijkstra mit Vorrangwarteschlange über ein offenes Feld |dx|, |dy| <= r um den Start.
int ref_dijkstra(const game::CellPos& s, const game::CellPos& g, int r) {
    const int W = 2 * r + 1;
    std::vector<int> dist(size_t(W) * W, 1 << 30);
    using Item = std::pair<int, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> q;
    auto id = [&](int x, int y) { return (y - s.y + r) * W + (x - s.x + r); };
    dist[size_t(id(s.x, s.y))] = 0;
    q.push({0, id(s.x, s.y)});
    static const int dxs[4] = {0, 1, 0, -1}, dys[4] = {-1, 0, 1, 0};
    while (!q.empty()) {
        const auto [d, i] = q.top();
        q.pop();
        if (d > dist[size_t(i)]) continue;
        const int x = s.x - r + i % W, y = s.y - r + i / W;
        if (x == g.x && y == g.y) return d;
        for (int k = 0; k < 4; ++k) {
            const int nx = x + dxs[k], ny = y + dys[k];
            if (std::abs(nx - s.x) > r || std::abs(ny - s.y) > r) continue;
            const int nd = d + ref_cost_of_step(x, y, g.x, g.y, dxs[k], dys[k]);
            if (nd < dist[size_t(id(nx, ny))]) {
                dist[size_t(id(nx, ny))] = nd;
                q.push({nd, id(nx, ny)});
            }
        }
    }
    return -1;
}

// Letzte Zelle der Linie vom Start zum Ziel nach "With no way" (0x4FB44A): Schritte wie die gerade Linie, jede Zelle
// einzeln auf der Ebene des Läufers, das Ziel und der 15. Schritt ungeprüft.
game::CellPos ref_last_of_line(game::Terrain& t, const game::CellPos& s, const game::CellPos& g) {
    const int dx = g.x - s.x, dy = g.y - s.y, ax = std::abs(dx), ay = std::abs(dy);
    const bool xm = ax >= ay;
    const int n = xm ? ax : ay, minor = xm ? ay : ax;
    int err = n / 2;
    game::CellPos cur = s, last = s;
    for (int i = 0; i < n; ++i) {
        err -= minor;
        const bool carry = err < 0;
        if (carry) err += n;
        if (xm) {
            cur.x += sgn(dx);
            if (carry) cur.y += sgn(dy);
        } else {
            cur.y += sgn(dy);
            if (carry) cur.x += sgn(dx);
        }
        if ((cur.x == g.x && cur.y == g.y) || i + 1 == 15) break;
        if (!t.walkable(cur.x, cur.y, s.floor)) break;
        last = cur;
    }
    return last;
}

}  // namespace

SACRED_TEST_DATA(path_exe_open_field) {
    const Vfs vfs(game_dir, "");
    game::SectorStore store(vfs);
    game::Terrain t(store);
    // Freies Feld: das erste Quadrat von 15 x 15 begehbaren Zellen auf dem Boden im Startgebiet.
    const int R = 7;
    game::CellPos c{0, 0, 0};
    bool found = false;
    for (int cy = 2440; cy < 2600 && !found; ++cy)
        for (int cx = 3140; cx < 3320 && !found; ++cx) {
            bool free_box = true;
            for (int y = cy - R; y <= cy + R && free_box; ++y)
                for (int x = cx - R; x <= cx + R; ++x)
                    if (!t.walkable(x, y, 0)) {
                        free_box = false;
                        break;
                    }
            if (free_box) {
                c = game::CellPos{cx, cy, 0};
                found = true;
            }
        }
    check(found, fmt("freies Feld von 15 x 15 Zellen gefunden: Mitte %d,%d", c.x, c.y));
    if (!found) return;
    game::PathOptions opt;
    opt.exe_search = true;
    opt.try_straight = false;
    const int offs[8][2] = {{7, 2}, {-5, 7}, {0, -7}, {6, 6}, {-7, -3}, {1, 7}, {-4, 4}, {7, 0}};
    int ok = 0, total = 0, diagonals = 0;
    for (const auto& o : offs) {
        const game::CellPos goal{c.x + o[0], c.y + o[1], 0};
        const game::Path p = game::find_path(t, c, goal, opt);
        ++total;
        const int manhattan = std::abs(o[0]) + std::abs(o[1]), cheb = (std::max)(std::abs(o[0]), std::abs(o[1]));
        const int ref = ref_dijkstra(c, goal, R);
        int diag = 0;
        game::CellPos cur = c;
        for (const game::CellPos& q : p.cells) {
            if (q.x != cur.x && q.y != cur.y) ++diag;
            cur = q;
        }
        diagonals += diag;
        const bool good = p.found && !p.partial && !p.straight && !p.cells.empty() && p.cells.back().x == goal.x &&
                          p.cells.back().y == goal.y && valid_way(t, c, p) && p.cost == ref && ref == manhattan &&
                          int(p.cells.size()) == manhattan - diag && int(p.cells.size()) >= cheb;
        if (good)
            ++ok;
        else
            check(false, fmt("offenes Feld (%d,%d): found=%d Zellen=%zu Kosten=%d Dijkstra=%d Manhattan=%d Schräg=%d",
                             o[0], o[1], p.found, p.cells.size(), p.cost, ref, manhattan, diag));
    }
    check(ok == total,
          fmt("offenes Feld: %d von %d Wegen enden am Ziel, Kosten = Dijkstra = Manhattan, Zellen = Manhattan "
              "- Schrägschritte (%d Schrägschritte)",
              ok, total, diagonals));
    check(diagonals > 0, "offenes Feld: der Rückweg macht aus L-Ecken Schrägschritte");
}

SACRED_TEST_DATA(path_exe_gap) {
    const Vfs vfs(game_dir, "");
    game::SectorStore store(vfs);
    game::Terrain t(store);
    // docs/re/movement.md "Seen" (#3069): westlich des Klosters ein Zaun der Zeile 2511 von 3201 bis 3212, eine freie
    // Zelle 3213,2511 zwischen seinem Ende und der Masse des Klosters; von 3208,2515 nach 3208,2507 geht es durch die
    // Lücke.
    int fence = 0;
    for (int x = 3201; x <= 3212; ++x)
        if (!t.walkable(x, 2511, 0)) ++fence;
    check(fence == 12 && t.walkable(3213, 2511, 0) && !t.walkable(3214, 2511, 0),
          fmt("Zaun 3201..3212,2511 geschlossen (%d von 12), Lücke 3213,2511 frei, Masse 3214,2511 zu", fence));
    const game::CellPos a{3208, 2515, 0}, goal{3208, 2507, 0};
    game::PathOptions opt;
    opt.exe_search = true;
    const game::Path p = game::find_path(t, a, goal, opt);
    bool via_gap = false;
    for (const game::CellPos& q : p.cells)
        if (q.x == 3213 && q.y == 2511) via_gap = true;
    check(p.found && !p.partial && !p.straight && valid_way(t, a, p) && !p.cells.empty() &&
              p.cells.back().x == goal.x && p.cells.back().y == goal.y,
          fmt("Zaun: Weg gefunden, %zu Zellen, Kosten %d, %d Zellen erreicht", p.cells.size(), p.cost, p.expanded));
    check(via_gap, "Zaun: der Weg führt durch die Lücke 3213,2511");
    bool all_walkable = true;
    for (const game::CellPos& q : p.cells)
        if (!t.walkable(q.x, q.y, q.floor)) all_walkable = false;
    check(all_walkable, "Zaun: jede Zelle des Wegs ist begehbar");
    // Zum Vergleich der A*-Weg: auch er geht durch die Lücke.
    const game::Path astar = game::find_path(t, a, goal);
    bool astar_gap = false;
    for (const game::CellPos& q : astar.cells)
        if (q.x == 3213 && q.y == 2511) astar_gap = true;
    check(astar.found && astar_gap, fmt("Zaun: A*-Weg ebenfalls durch die Lücke, %zu Zellen gegen %zu der Exe-Suche",
                                        astar.cells.size(), p.cells.size()));
}

SACRED_TEST_DATA(path_exe_no_way) {
    const Vfs vfs(game_dir, "");
    game::SectorStore store(vfs);
    game::Terrain t(store);
    // Ein begehbares Ziel im Fenster, das von keiner Seite zu erreichen ist (Flutung über die Seitennachbarn auf dem
    // Boden), und dessen Linie mit mindestens einer freien Zelle beginnt.
    const game::CellPos starts[4] = {{3208, 2515, 0}, {3237, 2527, 0}, {3205, 2499, 0}, {3256, 2584, 0}};
    bool tested = false;
    for (const game::CellPos& s : starts) {
        const int half = 27, W = 2 * half + 1;
        std::vector<char> seen(size_t(W) * W, 0);
        std::vector<int> st;
        auto id = [&](int x, int y) { return (y - s.y + half) * W + (x - s.x + half); };
        seen[size_t(id(s.x, s.y))] = 1;
        st.push_back(id(s.x, s.y));
        while (!st.empty()) {
            const int i = st.back();
            st.pop_back();
            const int x = s.x - half + i % W, y = s.y - half + i / W;
            static const int dxs[4] = {0, 1, 0, -1}, dys[4] = {-1, 0, 1, 0};
            for (int k = 0; k < 4; ++k) {
                const int nx = x + dxs[k], ny = y + dys[k];
                if (std::abs(nx - s.x) > half || std::abs(ny - s.y) > half) continue;
                if (seen[size_t(id(nx, ny))] || !t.walkable(nx, ny, 0)) continue;
                seen[size_t(id(nx, ny))] = 1;
                st.push_back(id(nx, ny));
            }
        }
        game::CellPos goal{0, 0, 0};
        game::CellPos last = s;
        bool have = false;
        for (int y = s.y - half; y <= s.y + half && !have; ++y)
            for (int x = s.x - half; x <= s.x + half && !have; ++x) {
                if (seen[size_t(id(x, y))] || !t.walkable(x, y, 0)) continue;
                const game::CellPos g{x, y, 0};
                const game::CellPos l = ref_last_of_line(t, s, g);
                if (std::abs(g.x - s.x) + std::abs(g.y - s.y) < 6 || (l.x == s.x && l.y == s.y)) continue;
                goal = g;
                last = l;
                have = true;
            }
        if (!have) continue;
        game::PathOptions opt;
        opt.exe_search = true;
        const game::Path p = game::find_path(t, s, goal, opt);
        const bool good = p.found && p.partial && !p.cells.empty() && p.cells.size() <= 14 + 4 && p.goal.x == last.x &&
                          p.goal.y == last.y && p.cells.back().x == last.x && p.cells.back().y == last.y &&
                          valid_way(t, s, p);
        check(good,
              fmt("Ziel %d,%d von %d,%d aus nicht erreichbar: Teilweg zur letzten Zelle der Linie %d,%d, "
                  "found=%d partial=%d Zellen=%zu Ziel %d,%d",
                  goal.x, goal.y, s.x, s.y, last.x, last.y, p.found, p.partial, p.cells.size(), p.goal.x, p.goal.y));
        tested = true;
        break;
    }
    check(tested, "es gibt ein Ziel im Fenster, das vom Start aus nicht erreichbar ist");
}

SACRED_TEST_DATA(path_exe_regression_astar) {
    const Vfs vfs(game_dir, "");
    game::SectorStore store(vfs);
    game::Terrain t(store);
    // Gemessen vor der Änderung (game_path): Platz -> Garten um das Kloster, 24 Zellen und 175 Knoten mit A*.
    const game::CellPos a{3237, 2527, 0}, goal{3244, 2506, 0};
    const game::Path p = game::find_path(t, a, goal);
    game::PathOptions off;
    off.exe_search = false;
    const game::Path q = game::find_path(t, a, goal, off);
    bool same = p.cells.size() == q.cells.size() && p.expanded == q.expanded;
    for (size_t i = 0; same && i < p.cells.size(); ++i)
        same = p.cells[i].x == q.cells[i].x && p.cells[i].y == q.cells[i].y && p.cells[i].floor == q.cells[i].floor;
    check(p.found && p.cells.size() == 24 && p.expanded == 175 && p.cost == -1 && same,
          fmt("A* unverändert (exe_search aus): %zu Zellen (erwartet 24), %d Knoten (erwartet 175)", p.cells.size(),
              p.expanded));
    // Dasselbe mit der Suche der Exe: gleicher Weg ans Ziel, eigene Länge.
    game::PathOptions on;
    on.exe_search = true;
    const game::Path e = game::find_path(t, a, goal, on);
    check(e.found && !e.partial && valid_way(t, a, e) && !e.cells.empty() && e.cells.back().x == goal.x &&
              e.cells.back().y == goal.y && e.cost >= 0,
          fmt("Exe-Suche Platz -> Garten: %zu Zellen (A*: %zu), Kosten %d, %d Zellen erreicht", e.cells.size(),
              p.cells.size(), e.cost, e.expanded));
}

SACRED_TEST_DATA(path_exe_measured) {
    const Vfs vfs(game_dir, "");
    game::SectorStore store(vfs);
    game::Terrain t(store);
    game::PathOptions on;
    on.exe_search = true;
    // docs/re/movement.md "Probed" (#1344): die Seraphim aus der Kapelle (Stockwerk 1, 3236,2511) Richtung 3986,1813
    // hält auf das Teilziel 3255,2493 auf dem Boden zu (k = 27, d = 1026, Schritt (+19, -18)).
    const game::CellPos s{3236, 2511, 1};
    const game::Path p = game::find_path(t, s, game::CellPos{3986, 1813, 0}, on);
    check(p.leg && p.goal.x == 3255 && p.goal.y == 2493,
          fmt("Teilziel der Seraphim: %d,%d (erwartet 3255,2493)", p.goal.x, p.goal.y));
    bool west_exit = false;
    for (const game::CellPos& q : p.cells)
        if (q.x == 3227 && q.y == 2517) west_exit = true;
    std::printf(
        "     Weg der Seraphim zum Teilziel: found=%d partial=%d %zu Zellen, endet bei %d,%d Ebene %d, über den "
        "Westausgang 3227,2517: %s\n",
        p.found, p.partial, p.cells.size(), p.cells.empty() ? 0 : p.cells.back().x,
        p.cells.empty() ? 0 : p.cells.back().y, p.cells.empty() ? -1 : p.cells.back().floor, west_exit ? "ja" : "nein");
    // Der Westausgang ist keine Erwartung: das Original sucht bei jedem Tick neu (docs/re/movement.md "Searching
    // again"), der Einzelweg muss nicht dort entlangführen. Geprüft wird nur, dass die Suche den Weg zum Teilziel
    // findet.
    check(p.found && !p.partial && !p.cells.empty() && p.cells.back().x == 3255 && p.cells.back().y == 2493 &&
              p.cells.back().floor == 0 && valid_way(t, s, p),
          "Weg der Seraphim aus der Kapelle erreicht das Teilziel 3255,2493 auf dem Boden");
    // Kapelle -> Platz mit der Suche der Exe: endet am Ziel auf dem Boden.
    const game::CellPos plaza{3237, 2527, 0};
    const game::Path k = game::find_path(t, s, plaza, on);
    check(k.found && !k.partial && !k.cells.empty() && k.cells.back().x == plaza.x && k.cells.back().y == plaza.y &&
              k.cells.back().floor == 0 && valid_way(t, s, k),
          fmt("Kapelle -> Platz mit der Suche der Exe: %zu Zellen, Kosten %d, Ebene am Ende %d", k.cells.size(), k.cost,
              k.cells.empty() ? -1 : k.cells.back().floor));
}
