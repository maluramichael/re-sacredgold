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
constexpr double kSearchAgain = 2.5;   // Skriptweg einer Kreatur wieder suchen (0x4F5EF3, Spieler: 0,5)
constexpr double kFirstPoint = 100.0;  // ... und nach dem ersten Punkt (0x4F5F6A)
// Gefolge (0x4EF150 mit 4 und 0x100, Bewegen 0x4F4770): zwischen 150 und 240 um den Helden steht es.
constexpr double kStepOffWithin = 150.0;
constexpr double kFollowFrom = 240.0;
constexpr double kAimAgainFrom = 270.0;  // unterwegs wieder auf den Helden zielen ...
constexpr double kStopWithin = 200.0;    // ... und so nah bei ihm stehenbleiben
constexpr double kPutNearFrom = 1500.0;  // weiter weg wird es in die Nähe gesetzt (0x4EBF20)
constexpr double kPutNearAt = 1024.0;    // die Exe teilt noch durch den Zoom ihrer Kamera
constexpr double kDanger = 300.0;        // Feind beim Helden: ein Begleiter weiter als kDangerWait wartet
constexpr double kDangerWait = 500.0;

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
    c.settled = false;
    settle(c);
}

void CreatureBrain::settle(Creature& c) {
    if (c.settled || !sector_loaded(c.x, c.y)) return;
    c.settled = true;
    // Das Original führt jede Kreatur schon beim Erzeugen durch die Bewegung seines Objektverwalters (sdk_CREATE
    // 0x5FBB61, CreateNPC 0x483302, beide 0x5FCCB0); die Typen 0x300 bis 0x39C sind Effekte und nimmt sie aus.
    if (c.floor != 0 || (c.type >= 0x300 && c.type <= 0x39C)) return;
    if (!terrain_.belongs_upstairs(c.cell_x(), c.cell_y())) return;
    c.floor = 1;
    if (unit_to_cell(c.home_x) == c.cell_x() && unit_to_cell(c.home_y) == c.cell_y()) c.home_floor = 1;
    if (c.goto_pending && c.goto_floor == 0) c.goto_floor = 1;
}

bool CreatureBrain::order_walk(Creature& c, double ux, double uy, Stride stride, bool search, int floor) {
    if (!sector_loaded(c.x, c.y) || !sector_loaded(ux, uy)) {
        ++stats_.blocked;
        return false;
    }
    const CellPos start{c.cell_x(), c.cell_y(), c.floor};
    const CellPos goal{unit_to_cell(ux), unit_to_cell(uy), floor};
    std::vector<CellPos> cells;
    std::vector<WayPoint> way;
    std::vector<int> floors;
    if (goal.x == start.x && goal.y == start.y) {
        way.push_back(WayPoint{ux, uy});
        floors.push_back(start.floor);
    } else if (search) {
        PathOptions opt;
        opt.exe_search = exe_search_;
        if (opt.exe_search) opt.radius = path_radius(c.type);
        const Path p = find_path(terrain_, start, goal, opt);
        bool cut = false;
        // Ein Weg der Kreaturen läuft ganz ab, also ohne die Grenze von 12 Punkten.
        if (p.found) way_points(p, start, ux, uy, opt.exe_search, way, &floors, cut, false);
    } else if (straight_line(terrain_, start, goal, &cells) && !cells.empty()) {
        for (size_t i = 0; i < cells.size(); ++i) {
            const bool last = i + 1 == cells.size();
            way.push_back(last ? WayPoint{ux, uy}
                               : WayPoint{cell_center_units(cells[i].x), cell_center_units(cells[i].y)});
            floors.push_back(cells[i].floor);
        }
    }
    if (way.empty()) {
        ++stats_.blocked;
        return false;
    }
    c.way = std::move(way);
    c.way_floor = std::move(floors);
    c.next = 0;
    if (c.stride != stride) c.clip_time = 0;
    c.stride = stride;
    ++stats_.walks;
    return true;
}

bool CreatureBrain::script_walk(Creature& c, bool straight) {
    if (!sector_loaded(c.x, c.y) || !sector_loaded(c.goto_x, c.goto_y)) return false;
    const CellPos start{c.cell_x(), c.cell_y(), c.floor};
    const CellPos goal{unit_to_cell(c.goto_x), unit_to_cell(c.goto_y), c.goto_floor};
    PathOptions opt;
    opt.exe_search = true;
    opt.try_straight = straight;
    opt.radius = path_radius(c.type);
    const Path p = find_path(terrain_, start, goal, opt);
    std::vector<WayPoint> way;
    std::vector<int> floors;
    bool cut = false;
    if (p.found) way_points(p, start, c.goto_x, c.goto_y, true, way, &floors, cut, false);
    if (way.empty()) {
        ++stats_.blocked;
        c.way.clear();
        c.way_floor.clear();
        c.next = 0;
        return false;
    }
    if (!way_reaches(p, c.goto_x, c.goto_y)) {
        c.goto_x = cell_center_units(p.goal.x);
        c.goto_y = cell_center_units(p.goal.y);
    }
    c.way = std::move(way);
    c.way_floor = std::move(floors);
    c.next = 0;
    c.searched = !p.straight && c.way.size() >= 2;
    c.search_x = c.x;
    c.search_y = c.y;
    c.search_age = 0;
    if (c.stride != Stride::Walk) c.clip_time = 0;
    c.stride = Stride::Walk;
    ++stats_.walks;
    return true;
}

void CreatureBrain::move(Creature& c, double dt) {
    const double rate = types_.clip_rate(), stand_rate = types_.game_speed();
    if (!c.moving()) {
        if (c.stride != Stride::Stand) {
            c.stride = Stride::Stand;
            c.clip_time = 0;
        }
        c.clip_time += dt * stand_rate;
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
        double nx = p.x, ny = p.y;
        const bool reached = d <= left;
        if (reached) {
            left -= d;
        } else {
            nx = c.x + dx / d * left;
            ny = c.y + dy / d * left;
            left = 0;
        }
        const int cx = unit_to_cell(nx), cy = unit_to_cell(ny);
        const bool new_cell = cx != c.cell_x() || cy != c.cell_y();
        if (new_cell && !terrain_.walkable(cx, cy, c.floor)) {
            c.next = c.way.size();  // der Gang endet an der geschlossenen Zelle
            break;
        }
        c.x = nx;
        c.y = ny;
        if (reached) ++c.next;
        if (new_cell) {
            const LevelChange lc = terrain_.enter_cell(cx, cy, c.floor, c.on_stairs);
            if (lc.changed) {
                c.floor = lc.floor;
                if (lc.dx || lc.dy) {
                    c.x += lc.dx * kCellUnits;
                    c.y += lc.dy * kCellUnits;
                    c.next = c.way.size();
                }
            }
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

    // A hostile creature whose word is a farm animal's alone is a changeling's (art 36): the behaviour reads no
    // hostile bit (0x4EF150).
    if (c.hostile && f != 0x20u && !c.grazes()) {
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

void CreatureBrain::put_near(Creature& c, const Hero& hero) {
    // Ab hinter dem Helden in Schritten von 0,1 im Kreis: der erste Punkt, an dem es stehen kann und von dem ein Weg
    // zu ihm führt. Ohne einen solchen an seine Stelle (die Exe tut das nur bei Teleport und Pferden).
    const double behind = std::atan2(-hero.dir_y, -hero.dir_x);
    for (int k = 0; k < 63; ++k) {
        const double a = behind + 0.1 * k;
        const double x = hero.x + kPutNearAt * std::cos(a), y = hero.y + kPutNearAt * std::sin(a);
        if (!sector_loaded(x, y) || !terrain_.walkable(unit_to_cell(x), unit_to_cell(y), hero.floor)) continue;
        const Path p = find_path(terrain_, CellPos{unit_to_cell(x), unit_to_cell(y), hero.floor}, hero.cell());
        if (!p.found || !way_reaches(p, hero.x, hero.y)) continue;
        place(c, x, y, hero.floor);
        return;
    }
    place(c, hero.x, hero.y, hero.floor);
}

void CreatureBrain::step_off(Creature& c, const Hero& hero, Stride gait) {
    // Zu nah: der erste erreichbare Punkt um den Helden. Ein Begleiter nimmt bis zu zehnmal 220 in zufälliger
    // Richtung (rand() % 361 als Bogenmaß), ein Gefolgsmann 195 in Blickrichtung des Helden, dahinter und seitlich.
    const bool fighter = (c.flags & kFollowFighter) != 0;
    const double heading = std::atan2(hero.dir_y, hero.dir_x);
    static const double kSides[4] = {0.0, kPi, kPi / 2, -kPi / 2};
    for (int k = 0; k < (fighter ? 4 : 10); ++k) {
        const double a =
            fighter ? heading + kSides[k % 4] + (double(random() % 101) - 50.0) / 60.0 : double(random() % 361);
        const double r = fighter ? 195.0 : 220.0;
        const double x = hero.x + r * std::cos(a), y = hero.y + r * std::sin(a);
        if (!sector_loaded(x, y) || !terrain_.walkable(unit_to_cell(x), unit_to_cell(y), hero.floor)) continue;
        if (order_walk(c, x, y, gait, true, hero.floor)) return;
    }
}

void CreatureBrain::follow(Creature& c, const Hero& hero, bool danger) {
    const double d = flat_length(c.x - hero.x, c.y - hero.y);
    // On his way too (0x4F5EC0 to 0x4F5EE7): a gate can take the hero where no way leads from here (SAC-6751).
    if (d > kPutNearFrom) {
        put_near(c, hero);
        return;
    }
    if (!sector_loaded(c.x, c.y)) return;
    const Stride gait = hero.moved == Gait::Walk ? Stride::Walk : Stride::Run;
    const bool waits = danger && (c.flags & kFollowCompanion) != 0;
    if (c.moving()) {
        // Nur ein Weg zum Helden endet bei ihm; der Schritt zur Seite läuft zu Ende.
        const WayPoint end = c.way.back();
        const double off = flat_length(end.x - hero.x, end.y - hero.y);
        if (d <= kStopWithin && off < kStopWithin) {
            c.way.clear();
            c.way_floor.clear();
            c.next = 0;
        } else if (d > kAimAgainFrom && !waits && off > kCellUnits / 2) {
            order_walk(c, hero.x, hero.y, gait, true, hero.floor);
        }
        return;
    }
    if (waits && d > kDangerWait) return;
    if (d < kStepOffWithin)
        step_off(c, hero, gait);
    else if (d > kFollowFrom)
        order_walk(c, hero.x, hero.y, gait, true, hero.floor);
}

void CreatureBrain::update(Population& pop, const Hero& hero, double dt) {
    tick_acc_ += dt;
    look_acc_ += dt;
    const bool tick = tick_acc_ > kTick;
    if (tick) tick_acc_ = std::fmod(tick_acc_, kTick);
    const bool look = look_acc_ > kLook;
    if (look) look_acc_ = std::fmod(look_acc_, kLook);
    if (tick) ++stats_.ticks;
    bool danger = false;  // ein lebender Feind nah beim Helden (für wartende Begleiter)
    if (tick)
        for (const Creature& c : pop.creatures())
            danger = danger || (!c.gone && !c.dead && c.floor == hero.floor && c.hostile &&
                                flat_length(c.x - hero.x, c.y - hero.y) < kDanger);
    for (Creature& c : pop.creatures()) {
        if (c.gone || c.remote) continue;
        settle(c);
        // Fern und entladen: friert ein; das Gefolge wird unten zum Helden geholt.
        const bool frozen = c.moving() && !sector_loaded(c.x, c.y);
        if (frozen && !c.follows()) continue;
        if (!frozen) move(c, dt * c.time_factor);
        if (c.scripted) c.search_age += dt;
        if (!tick) continue;
        if (c.scripted && !c.moving()) c.scripted = false;
        if (c.goto_pending && !c.moving() && sector_loaded(c.x, c.y) && sector_loaded(c.goto_x, c.goto_y)) {
            c.goto_pending = false;
            c.scripted = script_walk(c, true);
        } else if (c.scripted && c.moving() && sector_loaded(c.x, c.y)) {
            bool again = c.search_age >= kSearchAgain;
            if (c.searched && c.next == 1) {
                const double fx = c.way[0].x - c.search_x, fy = c.way[0].y - c.search_y;
                again = again || fx * fx + fy * fy < kFirstPoint * kFirstPoint;
            }
            if (again) {
                // Unterwegs gilt das Ziel auf der Ebene, auf der die Kreatur jetzt steht, außer es liegt im Haus: die
                // Novizin der ersten Szene geht im nativen Lauf des Originals von draußen durch die Tür bis 3237,2514
                // (docs/slice.md, "Engine against these pictures"); eine Suche mit Ziel auf dem Boden bliebe in der
                // Tür.
                c.goto_floor = terrain_.belongs_upstairs(unit_to_cell(c.goto_x), unit_to_cell(c.goto_y)) ? 1 : c.floor;
                c.scripted = script_walk(c, !c.searched);
            }
        }
        // Kampf (game/combat.h) entscheidet selbst; eine Warteschlange der Skripte lässt eigenes Verhalten ruhen.
        if (c.scripted || c.fighting || c.queued) continue;
        if (c.follows()) {
            follow(c, hero, danger);  // schläft nie und folgt auch mit Dialog
            continue;
        }
        const double ax = std::fabs(c.x - hero.x), ay = std::fabs(c.y - hero.y);
        c.awake = ax <= kAwakeX && ay <= kAwakeY;
        for (const auto& p : extra_awake_)
            c.awake = c.awake || (std::fabs(c.x - p.first) <= kAwakeX && std::fabs(c.y - p.second) <= kAwakeY);
        if (!c.awake || !sector_loaded(c.x, c.y)) continue;
        ++stats_.decisions;
        decide(c, hero, look);
    }
}

}  // namespace sacred::game
