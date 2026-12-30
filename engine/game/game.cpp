#include "game/game.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "game/terrain.h"

namespace sacred::game {

void Game::place_hero(const CellPos& c) {
    hero_ = Hero{};
    hero_.x = cell_center_units(c.x);
    hero_.y = cell_center_units(c.y);
    hero_.floor = (std::max)(0, c.floor);
    if (hero_.floor > 0) {
        const BuildingRef b = terrain_.building(c.x, c.y);
        if (b.valid && terrain_.floor_count(b) >= hero_.floor) {
            hero_.building = b.index;
            states_[b.index] = uint16_t(1u << hero_.floor);
        } else {
            hero_.floor = 0;
        }
    }
}

namespace {

constexpr double kTick = 0.1;          // Welttakt (docs/re/ai.md "The world's tick")
constexpr double kSearchAgain = 0.5;   // Spieler: so oft wird wieder gesucht (0x4F5EF3)
constexpr double kFirstPoint = 100.0;  // ... und nach dem ersten Punkt, wenn er so nah an der Suche liegt (0x4F5F6A)
constexpr double kRunOn = 0.1;         // Gangbewegung am Ort nach der Ankunft (bis zum zweiten Takt)
constexpr double kStandFade = 0.15;    // 0x4F717C
constexpr double kMoveFade = 0.125;    // 0x4F552F, geteilt durch Takt / 100
constexpr double kFadeMax = 0.2;       // 0x593343
constexpr double kCornerPush = 14.0;   // 0x9556E0
constexpr size_t kWayCells = 12;       // 13 Punkte mit dem Läufer (0x4F7A47)

}  // namespace

bool way_reaches(const Path& p, double gx, double gy) {
    return !p.leg && !p.partial && p.goal.x == unit_to_cell(gx) && p.goal.y == unit_to_cell(gy);
}

void way_points(const Path& p, const CellPos& start, double gx, double gy, bool exe, std::vector<WayPoint>& way,
                std::vector<int>* floors, bool& cut, bool limit) {
    way.clear();
    if (floors) floors->clear();
    cut = false;
    const bool exact = way_reaches(p, gx, gy);
    auto center = [&](const CellPos& c) {
        WayPoint w{cell_center_units(c.x), cell_center_units(c.y)};
        if (exe) w = WayPoint{std::floor(w.x), std::floor(w.y)};
        return w;
    };
    if (p.straight) {
        // Gerader Weg: zwei Punkte, der Läufer und das Ziel.
        way.push_back(exact ? WayPoint{gx, gy} : center(p.goal));
        if (floors) floors->push_back(p.cells.empty() ? start.floor : p.cells.back().floor);
        return;
    }
    for (size_t i = 0; i < p.cells.size(); ++i) {
        if (exe && limit && way.size() >= kWayCells) {
            cut = true;
            return;
        }
        const CellPos& c = p.cells[i];
        WayPoint w = center(c);
        if (i + 1 == p.cells.size()) {
            if (exact) w = WayPoint{gx, gy};
        } else if (exe) {
            const CellPos& n = p.cells[i + 1];
            if (std::abs(n.x - c.x) == 1 && std::abs(n.y - c.y) == 1 && n.floor == c.floor) {
                w.x += kCornerPush * (n.x - c.x);
                w.y += kCornerPush * (n.y - c.y);
            }
        }
        way.push_back(w);
        if (floors) floors->push_back(c.floor);
    }
    if (way.empty() && exact) {
        way.push_back(WayPoint{gx, gy});
        if (floors) floors->push_back(start.floor);
    }
}

void Game::stop() {
    hero_.way.clear();
    hero_.next = 0;
    hero_.gait = Gait::Stand;
    hero_.direct = false;
    hero_.cut = false;
    hero_.run_on = 0;
    backwards_ = false;
}

void Game::arrive() {
    stop();
    hero_.run_on = kRunOn;
}

void Game::face(double dx, double dy) {
    const double l = std::sqrt(dx * dx + dy * dy);
    if (l < 1e-9) return;
    hero_.dir_x = dx / l;
    hero_.dir_y = dy / l;
}

bool Game::find_way(double ux, double uy, int floor, bool straight) {
    const CellPos start_cell = hero_.cell();
    const CellPos goal{unit_to_cell(ux), unit_to_cell(uy), floor};
    PathOptions opt;
    opt.exe_search = cfg_.exe_path_search;
    opt.try_straight = straight;
    opt.flying = flying_;
    Path p = find_path(terrain_, start_cell, goal, opt);
    last_path_ = p;
    if (!p.found) return false;
    std::vector<WayPoint> way;
    bool cut = false;
    way_points(p, start_cell, ux, uy, cfg_.exe_path_search, way, nullptr, cut);
    if (way.empty()) return false;
    // Das gesuchte Ziel wird zum Ziel des Befehls (0x4FB3B0): ein Teilziel oder Teilweg endet dort.
    const bool exact = way_reaches(p, ux, uy);
    hero_.target_x = exact ? ux : cell_center_units(p.goal.x);
    hero_.target_y = exact ? uy : cell_center_units(p.goal.y);
    hero_.target_floor = floor;
    hero_.way = std::move(way);
    hero_.next = 0;
    hero_.cut = cut;
    hero_.searched = !p.straight && hero_.way.size() >= 2;  // 0x4F543C: ab drei Punkten mit dem Läufer
    hero_.walk_x = hero_.search_x = hero_.x;
    hero_.walk_y = hero_.search_y = hero_.y;
    hero_.search_age = 0;
    return true;
}

std::vector<CellPos> Game::nearest_ground(int rings) {
    const CellPos at = hero_.cell();
    std::vector<CellPos> ground;
    for (int r = 1; r <= rings && ground.empty(); ++r)
        for (int dy = -r; dy <= r; ++dy)
            for (int dx = -r; dx <= r; ++dx)
                if ((std::max)(std::abs(dx), std::abs(dy)) == r && terrain_.walkable(at.x + dx, at.y + dy, at.floor))
                    ground.push_back(CellPos{at.x + dx, at.y + dy, at.floor});
    return ground;
}

bool Game::may_enter(int cx, int cy) const {
    return terrain_.passable(cx, cy, hero_.floor, flying_) &&
           !(mounted_ && terrain_.mount_blocked(cx, cy, hero_.floor));
}

void Game::start(Gait gait) {
    hero_.gait = gait;
    hero_.moved = gait;
    hero_.run_on = 0;
}

bool Game::walk_to(double ux, double uy, int floor, Gait gait) {
    if (!find_way(ux, uy, floor, true)) return false;
    hero_.direct = false;
    backwards_ = false;
    start(gait);
    return true;
}

void Game::steer(double ux, double uy, Gait gait) {
    backwards_ = false;
    const double speed = gait == Gait::Walk ? cfg_.walk_speed : cfg_.run_speed;
    const double dx = ux - hero_.x, dy = uy - hero_.y;
    const double d = std::sqrt(dx * dx + dy * dy);
    if (d < 1.0) {
        if (hero_.gait != Gait::Stand) arrive();
        return;
    }
    const double lx = dx / d, ly = dy / d;
    const double reach = (std::min)(d, speed);
    const int floor = hero_.floor;
    int cx = hero_.cell_x(), cy = hero_.cell_y();
    WayPoint end{hero_.x, hero_.y};
    for (int s = 1;; ++s) {
        const double at = (std::min)(double(s), reach);
        const double x = hero_.x + lx * at, y = hero_.y + ly * at;
        const int nx = unit_to_cell(x), ny = unit_to_cell(y);
        if (nx != cx || ny != cy) {
            if (!may_enter(nx, ny)) {
                // Um die Zelle herum: eine der beiden Zellen neben dem Schritt, deren Richtung am ehesten zum Ziel
                // führt (0x4FB7E0; die drei Schwellen der Exe sind hier zum besten Wert über -0,6 vereinfacht).
                const int sx = nx - cx, sy = ny - cy;
                const bool corner = sx != 0 && sy != 0;
                const CellPos side[2] = {
                    corner ? CellPos{nx, cy, floor} : CellPos{cx + (sx ? 0 : 1), cy + (sy ? 0 : 1), floor},
                    corner ? CellPos{cx, ny, floor} : CellPos{cx - (sx ? 0 : 1), cy - (sy ? 0 : 1), floor}};
                double best = -0.6;
                for (const CellPos& c : side) {
                    if (!terrain_.passable(c.x, c.y, floor, flying_)) continue;
                    const double ox = c.x - cx, oy = c.y - cy;
                    const double cosine = (ox * lx + oy * ly) / std::sqrt(ox * ox + oy * oy);
                    if (cosine <= best) continue;
                    best = cosine;
                    end = WayPoint{cell_center_units(c.x), cell_center_units(c.y)};
                }
                break;
            }
            cx = nx;
            cy = ny;
        }
        end = WayPoint{x, y};
        if (at >= reach) break;
    }
    if (std::fabs(end.x - hero_.x) < 1.0 && std::fabs(end.y - hero_.y) < 1.0) {
        if (hero_.gait != Gait::Stand) arrive();
        return;
    }
    hero_.way.assign(1, end);
    hero_.next = 0;
    hero_.walk_x = hero_.x;
    hero_.walk_y = hero_.y;
    hero_.cut = false;
    hero_.searched = false;
    hero_.direct = true;
    start(gait);
}

void Game::release() {
    if (hero_.direct && hero_.gait != Gait::Stand) arrive();
    hero_.direct = false;
}

void Game::advance(double dt) {
    const double speed = hero_.gait == Gait::Walk ? cfg_.walk_speed : cfg_.run_speed;
    double left = speed * dt + hero_.carry;
    hero_.carry = 0;
    while (left > 1e-9 && hero_.next < hero_.way.size()) {
        const WayPoint w = hero_.way[hero_.next];
        const double dx = w.x - hero_.walk_x, dy = w.y - hero_.walk_y;
        const double d = std::sqrt(dx * dx + dy * dy);
        if (d > 1e-6) {
            const double facing = backwards_ ? -1.0 : 1.0;
            hero_.dir_x = dx / d * facing;
            hero_.dir_y = dy / d * facing;
        }
        if (d <= left) {
            hero_.walk_x = w.x;
            hero_.walk_y = w.y;
            left -= d;
            // The exe steps in whole units and passes a point only when the step is longer than the way to it
            // (0x5954CD to 0x595572, rest in +0x379). Without this the hero turned round at a point for ever.
            if (left < 1.0) {
                hero_.carry = left;
                left = 0;
            } else {
                ++hero_.next;
            }
        } else {
            hero_.walk_x += dx / d * left;
            hero_.walk_y += dy / d * left;
            left = 0;
        }
        // Eine Zelle, die den Schritt abweist, lässt den Helden an seinem Platz (0x593CE0); der Gang läuft weiter.
        const CellPos prev = hero_.cell();
        const int nx = unit_to_cell(hero_.walk_x), ny = unit_to_cell(hero_.walk_y);
        if ((nx != prev.x || ny != prev.y) && !may_enter(nx, ny)) continue;
        const double mx = hero_.walk_x - hero_.x, my = hero_.walk_y - hero_.y;
        hero_.distance += std::sqrt(mx * mx + my * my);
        hero_.x = hero_.walk_x;
        hero_.y = hero_.walk_y;
        entered(prev);
    }
}

void Game::animate(double dt) {
    const Gait want = hero_.gait != Gait::Stand ? hero_.gait : (hero_.run_on > 0 ? hero_.moved : Gait::Stand);
    if (want != hero_.anim) {
        hero_.fade = hero_.anim;
        hero_.fade_time = hero_.clip_time;
        hero_.anim = want;
        hero_.clip_time = 0;
        const double pace = cfg_.clip_rate / cfg_.stand_rate;
        hero_.fade_len = want == Gait::Stand ? kStandFade : (std::min)(kFadeMax, kMoveFade / pace);
        hero_.fade_left = hero_.fade_len;
    }
    auto rate = [&](Gait g) { return g == Gait::Stand ? cfg_.stand_rate : cfg_.clip_rate; };
    hero_.clip_time += dt * rate(hero_.anim);
    if (hero_.fade_left > 0) {
        hero_.fade_time += dt * rate(hero_.fade);
        hero_.fade_left -= dt;
    }
    if (hero_.gait == Gait::Stand && hero_.run_on > 0) hero_.run_on -= dt;
}

void Game::update(double dt) {
    dt = (std::min)(dt, 0.3);  // wie 0x5941A0: Bildzeit auf 0,3 s begrenzt
    // Der Welttakt läuft auch im Stehen weiter, der Befehl fällt also irgendwo in ihn.
    hero_.tick += dt;
    const bool tick = hero_.tick > kTick;  // 0x60E350: starts again at 0, the rest is dropped
    if (tick) hero_.tick = 0;
    if (tick && hero_.gait != Gait::Stand && cfg_.exe_path_search && !hero_.direct) {
        // Erneute Suche im Welttakt (0x4F4770, Aufruf bei 0x4F6426).
        bool again = hero_.search_age >= kSearchAgain || (hero_.cut && hero_.way.size() - hero_.next < 2);
        if (hero_.searched && hero_.next == 1 && !hero_.way.empty()) {
            const double fx = hero_.way[0].x - hero_.search_x, fy = hero_.way[0].y - hero_.search_y;
            again = again || fx * fx + fy * fy < kFirstPoint * kFirstPoint;
        }
        // Ohne Weg endet der Gang (0x4F642B).
        if (again && !find_way(hero_.target_x, hero_.target_y, hero_.target_floor, !hero_.searched)) arrive();
    }
    if (hero_.gait != Gait::Stand) hero_.search_age += dt;
    if (hero_.gait != Gait::Stand) {
        advance(dt);
        if (hero_.next >= hero_.way.size() && !hero_.direct) {
            if (!hero_.cut || !find_way(hero_.target_x, hero_.target_y, hero_.target_floor, false)) arrive();
        }
    }
    animate(dt);
}

void Game::entered(const CellPos& prev) {
    const int cx = hero_.cell_x(), cy = hero_.cell_y();
    if (cx == prev.x && cy == prev.y) return;
    const LevelChange lc = terrain_.enter_cell(cx, cy, hero_.floor, hero_.on_stairs);
    if (entered_cells_.size() < 64) entered_cells_.push_back(CellPos{cx, cy, lc.changed ? lc.floor : hero_.floor});
    if (!lc.changed) return;
    if (lc.dx || lc.dy) {
        hero_.x += lc.dx * kCellUnits;
        hero_.y += lc.dy * kCellUnits;
        hero_.walk_x = hero_.x;
        hero_.walk_y = hero_.y;
        hero_.way.clear();  // der Weg galt für die alte Ebene; mit der Suche der Exe wird er neu gesucht
        hero_.next = 0;
        hero_.cut = cfg_.exe_path_search;
    }
    const uint32_t old_building = hero_.building;
    hero_.floor = lc.floor;
    if (lc.floor > 0 && lc.building.valid) {
        if (old_building && old_building != lc.building.index) states_[old_building] = 1;
        hero_.building = lc.building.index;
        states_[lc.building.index] = uint16_t(1u << lc.floor);
    } else {
        if (old_building) states_[old_building] = 1;  // Ausgang setzt 1
        hero_.building = 0;
    }
}

uint16_t Game::building_state(uint32_t building) const {
    auto it = states_.find(building);
    return it == states_.end() ? uint16_t(1) : it->second;
}

double Game::hero_height() {
    return terrain_.stand_height(hero_.x, hero_.y, hero_.floor);
}

double default_zoom(int height) {
    return (std::max)(1.0, std::floor(double(height) / 1000.0));
}

void click_point(const View& v, double sx, double sy, const CellPos& cell, double& ux, double& uy) {
    px_to_units(v.world_x(sx), v.world_y(sy), ux, uy);
    if (cell.floor != 0 || unit_to_cell(ux) != cell.x || unit_to_cell(uy) != cell.y) {
        ux = cell_center_units(cell.x);
        uy = cell_center_units(cell.y);
    }
    ux = std::floor(ux);
    uy = std::floor(uy);
}

void cell_to_screen(Terrain& t, const View& v, int cx, int cy, int floor, double& sx, double& sy) {
    const double X = cell_world_x(cx, cy), Y = cell_world_y(cx, cy) - t.cell_stand_px(cx, cy, floor);
    sx = v.screen_x(X);
    sy = v.screen_y(Y);
}

bool screen_to_cell(Terrain& t, const View& v, double sx, double sy, int hero_floor, CellPos& out) {
    const double wx = v.world_x(sx), wy = v.world_y(sy);
    double ux = 0, uy = 0;
    px_to_units(wx, wy, ux, uy);
    const int c0x = unit_to_cell(ux), c0y = unit_to_cell(uy);
    static const int kOff[3][2] = {{0, 0}, {1, 0}, {0, 1}};
    bool have = false, have_near = false;
    CellPos best, near_cell;
    int best_row = 0;
    double near_d = 1.6;
    // Die Exe sucht nur ab der Zelle auf Höhe 0 nach unten; zurück gehen wir für Gelände unter der Höhe 0.
    for (int step = -12; step <= 14; ++step) {
        for (const auto& o : kOff) {
            const int cx = c0x + step + o[0], cy = c0y + step + o[1];
            const Cell* g = t.ground(cx, cy);
            if (!g) continue;
            // Ebenen aufsteigend wie die Exe (0x616C6B bis 0x616F82): der Boden, Stockwerk 1, ein höheres nur als das
            // des Helden. Bei gleicher Höhe bleibt der erste Treffer, ein späterer muss höher liegen (0x616ED2): vor
            // der Kapellentür gilt so der Boden und nicht das Stockwerk, auf dem der Held noch steht (Karte 3593).
            const int levels[3] = {0, 1, hero_floor};
            const int nlev = hero_floor > 1 ? 3 : 2;
            for (int li = 0; li < nlev; ++li) {
                const int f = levels[li];
                const Cell* c = t.level_cell(cx, cy, f);
                if (f > 0) {
                    const BuildingRef b = t.building(cx, cy);
                    bool has = false;
                    if (!b.valid) continue;
                    c = t.floor_cell(b, f, cx, cy, &has);
                    if (!has) continue;
                }
                if (!c) continue;
                const int nib = c->ground & 0x0F;
                if (nib == 1 || nib == 2 || !Terrain::cell_walkable(c)) continue;
                const double X = cell_world_x(cx, cy), Y = cell_world_y(cx, cy) - t.cell_stand_px(cx, cy, f);
                const double d = std::fabs(wx - X) / 48.0 + std::fabs(wy - Y) / 24.0;
                if (d <= 1.0) {
                    const int row = cx + cy;
                    if (!have || row > best_row) {
                        have = true;
                        best_row = row;
                        best = CellPos{cx, cy, f};
                    }
                } else if (d < near_d) {
                    near_d = d;
                    near_cell = CellPos{cx, cy, f};
                    have_near = true;
                }
            }
        }
    }
    if (have)
        out = best;
    else if (have_near)
        out = near_cell;
    return have || have_near;
}

}  // namespace sacred::game
