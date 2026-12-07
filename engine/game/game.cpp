#include "game/game.h"

#include <algorithm>
#include <cmath>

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

void Game::stop() {
    hero_.way.clear();
    hero_.next = 0;
    if (hero_.gait != Gait::Stand) hero_.clip_time = 0;
    hero_.gait = Gait::Stand;
}

void Game::face(double dx, double dy) {
    const double l = std::sqrt(dx * dx + dy * dy);
    if (l < 1e-9) return;
    hero_.dir_x = dx / l;
    hero_.dir_y = dy / l;
}

bool Game::walk_to(double ux, double uy, int floor) {
    const CellPos start = hero_.cell();
    CellPos goal{unit_to_cell(ux), unit_to_cell(uy), floor};
    PathOptions opt;
    opt.exe_search = cfg_.exe_path_search;
    Path p = find_path(terrain_, start, goal, opt);
    last_path_ = p;
    if (!p.found) return false;
    const bool exact = !p.leg && !p.partial && p.goal.x == goal.x && p.goal.y == goal.y;
    std::vector<WayPoint> way;
    if (p.straight) {
        // Gerader Weg: zwei Punkte, der Läufer und das Ziel (docs/re/movement.md "The way's points").
        way.push_back(exact ? WayPoint{ux, uy} : WayPoint{cell_center_units(p.goal.x), cell_center_units(p.goal.y)});
    } else {
        for (size_t i = 0; i < p.cells.size(); ++i) {
            const bool last = i + 1 == p.cells.size();
            if (last && exact)
                way.push_back(WayPoint{ux, uy});
            else
                way.push_back(WayPoint{cell_center_units(p.cells[i].x), cell_center_units(p.cells[i].y)});
        }
    }
    if (way.empty()) {
        if (exact)
            way.push_back(WayPoint{ux, uy});
        else
            return false;
    }
    hero_.way = std::move(way);
    hero_.next = 0;
    if (hero_.gait != Gait::Run) hero_.clip_time = 0;
    hero_.gait = Gait::Run;
    return true;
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
        hero_.way.clear();  // der Weg galt für die alte Ebene
        hero_.next = 0;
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

void Game::update(double dt) {
    dt = (std::min)(dt, 0.3);  // wie 0x5941A0: Bildzeit auf 0,3 s begrenzt
    hero_.clip_time += dt * cfg_.clip_rate;
    if (hero_.gait != Gait::Run) return;
    double left = cfg_.run_speed * dt;
    while (left > 1e-9 && hero_.next < hero_.way.size()) {
        const WayPoint& w = hero_.way[hero_.next];
        const double dx = w.x - hero_.x, dy = w.y - hero_.y;
        const double d = std::sqrt(dx * dx + dy * dy);
        const CellPos prev = hero_.cell();
        if (d > 1e-6) {
            hero_.dir_x = dx / d;
            hero_.dir_y = dy / d;
        }
        if (d <= left) {
            hero_.x = w.x;
            hero_.y = w.y;
            left -= d;
            hero_.distance += d;
            ++hero_.next;
        } else {
            hero_.x += dx / d * left;
            hero_.y += dy / d * left;
            hero_.distance += left;
            left = 0;
        }
        entered(prev);
    }
    if (hero_.next >= hero_.way.size()) stop();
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

void cell_to_screen(Terrain& t, const View& v, int cx, int cy, double& sx, double& sy) {
    const double X = cell_world_x(cx, cy), Y = cell_world_y(cx, cy) - t.cell_ground_px(cx, cy);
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
    for (int step = -3; step <= 14; ++step) {
        for (const auto& o : kOff) {
            const int cx = c0x + step + o[0], cy = c0y + step + o[1];
            const Cell* g = t.ground(cx, cy);
            if (!g) continue;
            // Ebenen: die des Helden, der Boden, Stockwerk 1 (von draußen erreicht ein Klick das Erdgeschoss).
            int levels[3] = {hero_floor, 0, 1};
            int nlev = 1;
            if (hero_floor != 0) levels[nlev++] = 0;
            if (hero_floor != 1) levels[nlev++] = 1;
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
                double hpx = t.cell_ground_px(cx, cy);
                if (f >= 2) {
                    const double ccx = cell_center_units(cx), ccy = cell_center_units(cy);
                    hpx += (t.stand_height(ccx, ccy, f) - t.stand_height(ccx, ccy, 0)) * kModelPixels * kViewCos;
                }
                const double X = cell_world_x(cx, cy), Y = cell_world_y(cx, cy) - hpx;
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
