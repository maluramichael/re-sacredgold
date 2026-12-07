#include "game/actor_ai.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "game/path.h"
#include "game/terrain.h"

namespace sacred::game {
namespace {

constexpr double kTick = 0.1;       // Takt der Welt (docs/re/ai.md "The world's tick")
constexpr double kLook = 0.3;       // Umsehen des Helden (0x547070)
constexpr double kAwakeX = 1500.0;  // wach bis 1.500 entlang x und 1.000 entlang y ("Dormant and awake")
constexpr double kAwakeY = 1000.0;
constexpr double kLookRange = 1875.0;  // Reichweite des Umsehens
constexpr double kPi = 3.14159265358979323846;

bool is_hostile_mode(const Creature& c) {
    return c.hostile || (c.flags & 1u) != 0;
}

}  // namespace

CreatureBrain::CreatureBrain(Terrain& terrain, ActorTypes& types, uint32_t seed)
    : terrain_(terrain), types_(types), seed_(seed) {}

double CreatureBrain::rnd_range(double lo, double hi) {
    return lo + (hi - lo) * (double(random()) / 32767.0);
}

bool CreatureBrain::sector_loaded(double ux, double uy) const {
    const int cx = unit_to_cell(ux), cy = unit_to_cell(uy);
    if (cx < 0 || cy < 0 || cx >= kWorldCells || cy >= kWorldCells) return false;
    return terrain_.store().loaded(cx >> 6, cy >> 6);
}

void CreatureBrain::place(Creature& c, double ux, double uy, int floor) {
    c.x = ux;
    c.y = uy;
    c.floor = floor;
    c.way.clear();
    c.way_floor.clear();
    c.next = 0;
    c.stride = Stride::Stand;
}

bool CreatureBrain::order_walk(Creature& c, double ux, double uy, Stride stride, bool search) {
    if (!sector_loaded(c.x, c.y) || !sector_loaded(ux, uy)) {
        ++stats_.blocked;
        return false;
    }
    const CellPos start{c.cell_x(), c.cell_y(), c.floor};
    const CellPos goal{unit_to_cell(ux), unit_to_cell(uy), -1};
    std::vector<CellPos> cells;
    if (goal.x == start.x && goal.y == start.y) {
        cells.push_back(CellPos{start.x, start.y, start.floor});
    } else if (!straight_line(terrain_, start, goal, &cells) || cells.empty()) {
        cells.clear();
        if (search) {
            // Skriptbefehle (NPC_Goto) suchen einen Weg wie der Held (path.h).
            const Path p = find_path(terrain_, start, goal);
            if (p.found && !p.cells.empty()) {
                cells = p.cells;
                if (p.partial || p.leg) {
                    ux = cell_center_units(p.goal.x);
                    uy = cell_center_units(p.goal.y);
                }
            }
        }
        if (cells.empty()) {
            ++stats_.blocked;
            return false;
        }
    }
    // Wegpunkte wie beim Helden (docs/re/movement.md "The way's points"): Zellmitten, die Zielzelle ihr Punkt.
    c.way.clear();
    c.way_floor.clear();
    for (size_t i = 0; i < cells.size(); ++i) {
        WayPoint p;
        if (i + 1 == cells.size()) {
            p.x = ux;
            p.y = uy;
        } else {
            p.x = cell_center_units(cells[i].x);
            p.y = cell_center_units(cells[i].y);
        }
        c.way.push_back(p);
        c.way_floor.push_back(cells[i].floor);
    }
    c.next = 0;
    if (c.stride != stride) c.clip_time = 0;
    c.stride = stride;
    ++stats_.walks;
    return true;
}

void CreatureBrain::move(Creature& c, double dt) {
    const double rate = types_.clip_rate();
    if (!c.moving()) {
        if (c.stride != Stride::Stand) {
            c.stride = Stride::Stand;
            c.clip_time = 0;
        }
        c.clip_time += dt * rate;
        return;
    }
    const double speed = c.stride == Stride::Run ? types_.run_speed(c.type) : types_.walk_speed(c.type);
    double left = speed * (std::min)(dt, 0.3);
    c.clip_time += dt * rate;
    while (left > 0 && c.next < c.way.size()) {
        const WayPoint& p = c.way[c.next];
        const double dx = p.x - c.x, dy = p.y - c.y;
        const double d = std::sqrt(dx * dx + dy * dy);
        if (d > 1e-6) {
            c.dir_x = dx / d;
            c.dir_y = dy / d;
        }
        if (d <= left) {
            c.x = p.x;
            c.y = p.y;
            c.floor = c.way_floor[c.next];
            left -= d;
            ++c.next;
        } else {
            c.x += dx / d * left;
            c.y += dy / d * left;
            left = 0;
        }
    }
    if (!c.moving()) {
        c.way.clear();
        c.way_floor.clear();
        c.next = 0;
    }
}

void CreatureBrain::decide(Creature& c, const Hero& hero, bool look) {
    if (c.moving()) return;
    const ActorType& t = types_.get(c.type);
    if (t.category == 0x20) return;  // Krabbe und Fische (Typen 163 bis 166) bleiben auf ihrer Zelle
    // Erster Takt einer Enter-Kreatur ohne Marken (docs/re/ai.md, 0x542B20).
    if (!c.flags_set) {
        c.flags_set = true;
        if (c.flags == 0 && (c.origin == Origin::Enter || c.origin == Origin::Fill) && !c.dialog) {
            if (c.hostile)
                c.flags = 1;
            else if (t.creature_class == 6)
                c.flags = 0x20;
            else if (c.type == 78 || c.type == 79 || c.type == 82 || c.type == 104)
                c.flags = 0x10000000;
            else
                c.flags = 8;
        }
    }
    if (c.dialog) return;
    const double hx = c.x - hero.x, hy = c.y - hero.y;
    const double hd = std::sqrt(hx * hx + hy * hy);
    const double home_dx = c.x - c.home_x, home_dy = c.y - c.home_y;
    const double home_ax = std::fabs(home_dx), home_ay = std::fabs(home_dy);
    const uint32_t f = c.flags;

    if (is_hostile_mode(c)) {
        // Leerlauf feindlicher Kreaturen beim Umsehen des Helden (0x54EA30), ohne Kampf.
        if (!look || hd < 800.0 || hd > kLookRange) return;
        if (random() % 10 == 9) return;  // Geste: hier keine eigene Bewegung
        if (random() % 4 != 0) return;
        if (c.origin == Origin::Enter || c.origin == Origin::Fill) {
            const double a = rnd_range(-30.0, 30.0) * kPi / 180.0;
            const double ca = std::cos(a), sa = std::sin(a);
            const double nx = hero.x + hx * ca - hy * sa, ny = hero.y + hx * sa + hy * ca;
            if (order_walk(c, nx, ny, Stride::Walk)) {
                c.home_x = nx;
                c.home_y = ny;
            }
        } else if (random() % 4 == 0) {
            order_walk(c, c.home_x, c.home_y, Stride::Walk);
        } else {
            order_walk(c, c.x + rnd_range(-150, 150), c.y + rnd_range(-150, 150), Stride::Walk);
        }
        return;
    }
    if (f & (0x800u | 0x1000u)) return;
    if (f & (0x40u | 0x80u)) {
        // Wildtier: Flucht vor dem Helden unter 300.
        if (hd < 300.0) {
            const double ax = std::fabs(hx), ay = std::fabs(hy);
            const double sx = hx >= 0 ? 1 : -1, sy = hy >= 0 ? 1 : -1;
            const double nx = c.x + sx * rnd_range(ax * 0.5, ax * 2.0 + 1) + rnd_range(-ay * 0.5, ay * 0.5);
            const double ny = c.y + sy * rnd_range(ay * 0.5, ay * 2.0 + 1) + rnd_range(-ax * 0.5, ax * 0.5);
            if (order_walk(c, nx, ny, Stride::Run)) ++stats_.flights;
            return;
        }
        if (home_ax > 380.0 || home_ay > 380.0) {
            order_walk(c, c.home_x + rnd_range(-50, 50), c.home_y + rnd_range(-50, 50), Stride::Walk);
            return;
        }
        if (random() % 101 == 0)
            order_walk(c, c.home_x + rnd_range(-100, 100), c.home_y + rnd_range(-100, 100), Stride::Walk);
        return;
    }
    if (f & (0x10u | 0x20u)) {
        // Nutztier: weicht dem Helden unter 200 auf den Spiegelpunkt aus.
        if (hd < 200.0) {
            order_walk(c, 2 * c.x - hero.x, 2 * c.y - hero.y, Stride::Walk);
            return;
        }
        if (random() % 101 == 0)
            order_walk(c, c.home_x + rnd_range(-150, 150), c.home_y + rnd_range(-150, 150), Stride::Walk);
        return;
    }
    if (f & 0x4000u) {
        // Wache: schlendert um den Posten, zurück über 90 entlang einer Achse.
        if (random() % 101 == 0) {
            order_walk(c, c.home_x + rnd_range(-200, 200), c.home_y + rnd_range(-200, 200), Stride::Walk);
            return;
        }
        if (home_ax > 90.0 || home_ay > 90.0) order_walk(c, c.home_x, c.home_y, Stride::Walk);
        return;
    }
    if (f & (0x8u | 0x400u | 0x10000000u)) {
        // Bürger (vereinfacht, siehe Kopf).
        if (home_ax > 400.0 || home_ay > 400.0) {
            order_walk(c, c.home_x, c.home_y, Stride::Walk);
            return;
        }
        if (random() % 101 == 0)
            order_walk(c, c.home_x + rnd_range(-200, 200), c.home_y + rnd_range(-200, 200), Stride::Walk);
        return;
    }
    // Ohne Flags: steht.
}

void CreatureBrain::update(Population& pop, const Hero& hero, double dt) {
    tick_acc_ += dt;
    look_acc_ += dt;
    const bool tick = tick_acc_ > kTick;
    if (tick) tick_acc_ = std::fmod(tick_acc_, kTick);
    const bool look = look_acc_ > kLook;
    if (look) look_acc_ = std::fmod(look_acc_, kLook);
    if (tick) ++stats_.ticks;
    for (Creature& c : pop.creatures()) {
        if (c.gone) continue;
        if (c.moving()) {
            if (!sector_loaded(c.x, c.y)) continue;  // fern und entladen: friert ein
            move(c, dt);
        } else {
            move(c, dt);
        }
        if (!tick) continue;
        if (c.scripted && !c.moving()) c.scripted = false;
        if (c.goto_pending && !c.moving() && sector_loaded(c.x, c.y) && sector_loaded(c.goto_x, c.goto_y)) {
            c.goto_pending = false;
            c.scripted = order_walk(c, c.goto_x, c.goto_y, Stride::Walk, true);
        }
        if (c.scripted || c.fighting) continue;  // Kampf (game/combat.h) entscheidet selbst
        const double ax = std::fabs(c.x - hero.x), ay = std::fabs(c.y - hero.y);
        c.awake = ax <= kAwakeX && ay <= kAwakeY;
        if (!c.awake || !sector_loaded(c.x, c.y)) continue;
        ++stats_.decisions;
        decide(c, hero, look);
    }
}

}  // namespace sacred::game
