// Laufen (S8) gegen das Original: Wege, Orte, Zeiten und Tempo, wie im Speicher von
// Sacred.exe 2.28 gemessen hat (Lauf s8-walk, 07.12.2026; docs/module-game.md "Laufen gegen das Original"). Die
// Seraphim mit der Wegsuche der Exe, feste Schritte von 1/60 s.
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "game/camera.h"
#include "game/game.h"
#include "game/path.h"
#include "game/start.h"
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

constexpr double kStep = 1.0 / 60.0;

struct Walker {
    Vfs vfs;
    game::SectorStore store;
    game::Terrain terrain;
    game::HeroConfig cfg;
    game::Game g;

    explicit Walker(const std::string& dir)
        : vfs(dir, ""), store(vfs), terrain(store), cfg(config(vfs)), g(terrain, cfg) {}

    static game::HeroConfig config(const Vfs& vfs) {
        const game::HeroSetup s = game::load_hero_setup(vfs, 1);
        game::HeroConfig c;
        c.run_speed = s.run_speed;
        c.walk_speed = s.walk_speed;
        c.clip_rate = s.clip_rate;
        c.stand_rate = s.game_speed;
        c.exe_path_search = true;
        return c;
    }
    // Held an eine Lage in Welteinheiten stellen (wie aus dem Speicher des Originals gelesen).
    void at(double ux, double uy, int floor) {
        g.place_hero(game::CellPos{game::unit_to_cell(ux), game::unit_to_cell(uy), floor});
        game::Hero h = g.hero();
        h.x = h.walk_x = ux;
        h.y = h.walk_y = uy;
        g.restore(h, g.building_states());
    }
    // Läuft, bis der Held steht; Rückgabe Sekunden.
    double run(double limit = 20) {
        double t = 0;
        while (g.hero().gait != game::Gait::Stand && t < limit) {
            g.update(kStep);
            t += kStep;
        }
        return t;
    }
};

std::string cells_of(const std::vector<game::CellPos>& cells, size_t n) {
    std::string r;
    for (size_t i = 0; i < cells.size() && i < n; ++i) r += fmt("%s%d,%d", i ? " " : "", cells[i].x, cells[i].y);
    return r;
}

double off(const game::Hero& h, double x, double y) {
    return std::hypot(h.x - x, h.y - y);
}

}  // namespace

SACRED_TEST_DATA(walk_ways_of_the_original) {
    Walker w(game_dir);
    game::PathOptions opt;
    opt.exe_search = true;
    // Um den Zaun östlich des Platzes (Lauf g1): Wegpunkte der Exe beim Befehl.
    const game::Path fence = game::find_path(w.terrain, {3261, 2531, 0}, {3259, 2536, 0}, opt);
    const std::string g1 =
        "3260,2531 3259,2531 3258,2531 3257,2530 3256,2530 3255,2530 3255,2531 3255,2532 3256,2532 3256,2533 "
        "3257,2533 3257,2534";
    check(fence.found && cells_of(fence.cells, 12) == g1, "Weg um den Zaun: " + cells_of(fence.cells, 12));
    // Aus der Kapelle durch die Tür nach Osten (Lauf e1).
    const game::Path out = game::find_path(w.terrain, {3238, 2511, 1}, {3246, 2510, 0}, opt);
    const std::string e1 =
        "3238,2512 3238,2513 3238,2514 3238,2515 3238,2516 3238,2517 3238,2518 3238,2519 3238,2520 3239,2520 "
        "3240,2521 3241,2522 3241,2523 3242,2523 3243,2523 3244,2523 3244,2522 3244,2521 3245,2520 3246,2519";
    check(out.found && cells_of(out.cells, 20) == e1, "Weg aus der Kapelle: " + cells_of(out.cells, 20));
    // Die erneuten Suchen unterwegs prüfen die gerade Linie nicht mehr und führen trotzdem weiter nach Süden; von
    // keiner Zelle am Altar aus darf der Held im Kreis laufen.
    for (int x : {3236, 3238, 3239}) {
        Walker c(game_dir);
        c.at(game::cell_center_units(x), game::cell_center_units(2511), 1);
        const bool ok = c.g.walk_to(game::cell_center_units(3246), game::cell_center_units(2510), 0);
        const double t = c.run(30);
        check(ok && t < 15 && c.g.hero().floor == 0 && off(c.g.hero(), 174225, 134727) < 1,
              fmt("von %d,2511 aus der Kapelle: %.2f s, %.0f,%.0f", x, t, c.g.hero().x, c.g.hero().y));
    }
    // Punkte vor einem Schrägschritt um 14 in dessen Richtung (0x9556E0), im Speicher 3239,75 / 2520,76.
    std::vector<game::WayPoint> way;
    bool cut = false;
    game::way_points(out, {3238, 2511, 1}, game::cell_center_units(3246), game::cell_center_units(2510), true, way,
                     nullptr, cut);
    check(cut && way.size() == 12, fmt("Weg bei 12 Punkten abgeschnitten: %zu", way.size()));
    check(way.size() == 12 && way[9].x == std::floor(game::cell_center_units(3239)) + 14 &&
              way[9].y == std::floor(game::cell_center_units(2520)) + 14,
          fmt("Punkt vor dem Schrägschritt versetzt: %.0f,%.0f", way.size() > 9 ? way[9].x : 0.0,
              way.size() > 9 ? way[9].y : 0.0));
    // Die erneute Suche (Linie scheitert beim ersten Schritt) markiert eine geschlossene Zelle als offen: das 5 x 5
    // um den Läufer prüft um die weitergelaufenen Schritte versetzt. Das Original lief so in den Zaun.
    opt.try_straight = false;
    const game::Path again = game::find_path(w.terrain, {3257, 2530, 0}, {3259, 2536, 0}, opt);
    check(!w.terrain.walkable(3256, 2531, 0) && !again.cells.empty() && again.cells[0].x == 3256 &&
              again.cells[0].y == 2531,
          "erneute Suche wie im Original durch die geschlossene Zelle 3256,2531: " + cells_of(again.cells, 6));
}

// Karte 3593 (Orakellauf s3593): aus der Kapelle ein Klick vor die Tür. Das Original gibt ihm den Boden als Ziel
// (Befehl +0x160 = 0) und läuft durch die Tür; mit Stockwerk 1 führte die Suche außen herum nach Westen ins Leere.
SACRED_TEST_DATA(walk_click_out_of_the_chapel) {
    Walker w(game_dir);
    game::View v;
    v.width = 1024;
    v.height = 768;
    // Neben dem Start in der Kapelle bleibt ein Klick auf dem Stockwerk (wie im Original, +0x160 = 1).
    w.at(173688, 134781, 1);
    v.center_on_units(w.g.hero().x, w.g.hero().y);
    game::CellPos c;
    bool hit = game::screen_to_cell(w.terrain, v, 397, 422, 1, c);
    check(hit && c.x == 3236 && c.y == 2513 && c.floor == 1,
          fmt("Klick in der Kapelle: %d,%d Stockwerk %d", c.x, c.y, c.floor));
    w.at(173688, 134888, 1);
    v.center_on_units(w.g.hero().x, w.g.hero().y);
    hit = game::screen_to_cell(w.terrain, v, 80, 650, 1, c);
    check(hit && c.x == 3237 && c.y == 2523 && c.floor == 0,
          fmt("Klick vor die Tür: %d,%d Stockwerk %d", c.x, c.y, c.floor));
    const bool ok = w.g.walk_to(game::cell_center_units(c.x), game::cell_center_units(c.y), c.floor);
    const double t = w.run(10);
    const bool there = ok && w.g.hero().floor == 0 && off(w.g.hero(), 173742, 135425) < 1;
    check(there, fmt("durch die Tür ans Ziel wie das Original: %.2f s, %.0f,%.0f", t, w.g.hero().x, w.g.hero().y));
}

// Karte 3601: die Steinbrücke östlich der Garnison. Gezeichneter Boden ist dort das Flussbett (0 bis -10 Pixel), die
// Figuren stehen bis 145 Modelleinheiten (rund 250 Pixel) darüber. Der Zeiger rechnet wie die Exe mit der Standhöhe.
SACRED_TEST_DATA(walk_click_on_the_bridge) {
    Walker w(game_dir);
    w.at(game::cell_center_units(3400), game::cell_center_units(2529), 0);
    check(std::fabs(w.g.hero_height() - 105) < 1, fmt("auf der Fahrbahn, Standhöhe %.1f", w.g.hero_height()));
    game::OriginalCamera cam;
    cam.follow(w.g.hero().x, w.g.hero().y, w.g.hero_height());
    game::View v;
    v.width = 1024;
    v.height = 768;
    v.cam_x = cam.x;
    v.cam_y = cam.y;
    // Der Held steht in der Bildmitte; ein Klick auf seine Füße meint seine Zelle.
    game::CellPos c;
    bool hit = game::screen_to_cell(w.terrain, v, 512, 384, 0, c);
    check(hit && c.x == 3400 && c.y == 2529 && c.floor == 0, fmt("Klick auf die Füße: %d,%d", c.x, c.y));
    // Vier Zellen weiter liegt die Fahrbahn 37,5 Modelleinheiten höher: (+192, +96 - 64) Pixel.
    hit = game::screen_to_cell(w.terrain, v, 704, 416, 0, c);
    check(hit && c.x == 3404 && c.y == 2529, fmt("Klick vier Zellen voraus: %d,%d", c.x, c.y));
    // Jede begehbare Zelle findet über ihren Bildpunkt eine Zelle: auf der Brücke selbst sich, auf der steilen Rampe
    // westlich auch die höhere Zelle schräg davor, deren Raute den Punkt mit überdeckt (so auch die Exe, die von
    // mehreren Treffern den höchsten nimmt).
    int tried = 0, exact = 0, flat = 0, flat_exact = 0;
    for (int cy = 2527; cy <= 2531; ++cy)
        for (int cx = 3394; cx <= 3414; ++cx) {
            if (!w.terrain.walkable(cx, cy, 0)) continue;
            double sx = 0, sy = 0;
            game::cell_to_screen(w.terrain, v, cx, cy, 0, sx, sy);
            const bool found = game::screen_to_cell(w.terrain, v, sx, sy, 0, c);
            ++tried;
            if (found && c.x - cx == c.y - cy && c.x - cx >= 0 && c.x - cx <= 1) ++exact;
            if (cx < 3397) continue;
            ++flat;
            if (found && c.x == cx && c.y == cy) ++flat_exact;
        }
    check(tried >= 90 && exact == tried, fmt("Brücke samt Rampe: %d von %d Zellen gefunden", exact, tried));
    check(flat >= 80 && flat_exact == flat, fmt("Brücke: %d von %d Zellen unter ihrem Bildpunkt", flat_exact, flat));
    // Hinüber.
    const bool ok = w.g.walk_to(game::cell_center_units(3416), game::cell_center_units(2529), 0);
    const double t = w.run(10);
    check(ok && w.g.hero().cell() == game::CellPos{3416, 2529, 0},
          fmt("über die Brücke: %.2f s, %d,%d", t, w.g.hero().cell().x, w.g.hero().cell().y));
}

SACRED_TEST_DATA(walk_times_and_places) {
    Walker w(game_dir);
    check(w.cfg.run_speed == 296 && w.cfg.walk_speed == 115,
          fmt("Tempo wie im Speicher (+0x375): Laufen %.0f, Gehen %.0f", w.cfg.run_speed, w.cfg.walk_speed));
    // Gerader Klick auf dem Platz (f1): 0,96 s bis zum angeklickten Punkt, nicht zur Mitte der Zelle.
    w.at(174171, 135586, 0);
    check(w.g.walk_to(173983, 135805, 0) && w.g.last_path().straight, "gerader Weg");
    double t = w.run();
    check(off(w.g.hero(), 173983, 135805) < 0.5 && std::fabs(t - 288.6 / 296) < 0.04,
          fmt("angekommen nach %.2f s bei %.0f,%.0f", t, w.g.hero().x, w.g.hero().y));
    // Dann die Gangbewegung noch am Ort, dann blendet das Stehen ein.
    check(w.g.hero().anim == game::Gait::Run, "angekommen: die Laufbewegung läuft noch");
    for (int i = 0; i < 8; ++i) w.g.update(kStep);
    check(w.g.hero().anim == game::Gait::Stand && w.g.hero().blend_weight() < 1, "dann blendet das Stehen ein");
    for (int i = 0; i < 12; ++i) w.g.update(kStep);
    check(w.g.hero().blend_weight() == 1.0, "Überblendung zu Ende");
    // Gehen mit Umschalt (f2): 115 Einheiten je Sekunde.
    check(w.g.walk_to(174188, 135679, 0, game::Gait::Walk), "Gehen");
    t = w.run();
    check(off(w.g.hero(), 174188, 135679) < 0.5 && std::fabs(t - 240.7 / 115) < 0.05,
          fmt("gegangen in %.2f s bei %.0f,%.0f", t, w.g.hero().x, w.g.hero().y));
    // Am Zaun (g1): das Original läuft nach rund 1 s bei 174791,135839 gegen die Zelle 3256,2531 und bleibt stehen.
    // Ob die erneute Suche durch sie führt, hängt wie dort an der genauen Lage; hier der Befehl von dem Punkt aus, an
    // dem das Original zum letzten Mal fündig wurde (174827,135820). Er bleibt an der Zelle hängen, und die Suche von
    // dort findet keinen Weg mehr.
    w.at(174827, 135820, 0);
    check(w.g.walk_to(game::cell_center_units(3259), game::cell_center_units(2536), 0), "Weg um den Zaun");
    t = w.run();
    check(off(w.g.hero(), 174791, 135839) < 8 && t < 1.0,
          fmt("am Zaun stehen geblieben nach %.2f s bei %.0f,%.0f (Original 174791,135839)", t, w.g.hero().x,
              w.g.hero().y));
}

SACRED_TEST_DATA(walk_held_button) {
    Walker w(game_dir);
    // Gehalten (h1): gerade auf den Zeiger zu, höchstens eine Sekunde weit; beim Loslassen bleibt er stehen.
    w.at(174171, 135586, 0);
    const double tx = 174171 - 2000, ty = 135586 + 1400;
    for (int i = 0; i < 60; ++i) {
        if (i % 6 == 0) w.g.steer(tx, ty);
        w.g.update(kStep);
    }
    const game::Hero h = w.g.hero();
    check(h.gait == game::Gait::Run && h.direct, "gehalten läuft er weiter");
    // Zeiger bei 800,600 (f3): im Speicher läuft das Ziel mit der Steigung 1/7 voraus, nicht auf den Bodenpunkt zu.
    const game::WayPoint to = game::held_point(h, 800 - 512, 600 - 384);
    check(to.x - h.x == 504 && to.y - h.y == 72,
          fmt("Richtung der gehaltenen Taste: %.0f,%.0f", to.x - h.x, to.y - h.y));
    check(!h.way.empty() && std::hypot(h.way[0].x - h.x, h.way[0].y - h.y) <= 297,
          "das Ziel liegt höchstens eine Sekunde voraus");
    const double x = h.x, y = h.y;
    w.g.release();
    for (int i = 0; i < 30; ++i) w.g.update(kStep);
    check(w.g.hero().gait == game::Gait::Stand && w.g.hero().x == x && w.g.hero().y == y,
          "losgelassen bleibt er sofort stehen");
}

// Die beiden gehaltenen Läufe des Orakels vom selben Punkt aus: erst der Befehl des Klicks, nach 0,4 s je Takt in die
// Richtung des Zeigers, dann loslassen.
SACRED_TEST_DATA(walk_held_like_the_original) {
    struct Run {
        const char* name;
        double x, y;     // Start
        double tx, ty;   // Ziel des ersten Befehls
        double sx, sy;   // Zeiger gegen die Bildmitte
        double seconds;  // Taste unten
        double end_x, end_y;
    };
    const Run runs[] = {{"f3", 174188, 135679, 174601, 135747, 288, 216, 3.0, 175009, 135852},
                        {"h1", 174791, 135839, 174762, 135961, -312, 36, 4.1, 173845, 136395}};
    for (const Run& r : runs) {
        Walker w(game_dir);
        w.at(r.x, r.y, 0);
        check(w.g.walk_to(r.tx, r.ty, 0), std::string(r.name) + ": Klick");
        for (int i = 0; i * kStep < r.seconds; ++i) {
            if (i * kStep > 0.4 && i % 6 == 0) {
                const game::WayPoint to = game::held_point(w.g.hero(), r.sx, r.sy);
                w.g.steer(to.x, to.y);
            }
            w.g.update(kStep);
        }
        w.g.release();
        check(off(w.g.hero(), r.end_x, r.end_y) < 60 && w.g.hero().gait == game::Gait::Stand,
              fmt("%s endet bei %.0f,%.0f (Original %.0f,%.0f)", r.name, w.g.hero().x, w.g.hero().y, r.end_x, r.end_y));
    }
}

SACRED_TEST_DATA(walk_deterministic) {
    // Gleiche Eingaben, gleiche Orte in jedem Schritt (S8 "fertig").
    std::vector<double> first, second;
    for (std::vector<double>* out : {&first, &second}) {
        Walker w(game_dir);
        w.g.place_hero(game::CellPos{3236, 2511, 1});
        const int orders[4][3] = {{3246, 2510, 0}, {3245, 2526, 0}, {3259, 2536, 0}, {3236, 2513, 1}};
        for (const auto& o : orders) {
            w.g.walk_to_cell(game::CellPos{o[0], o[1], o[2]});
            for (int i = 0; i < 300; ++i) {
                w.g.update(kStep);
                out->push_back(w.g.hero().x);
                out->push_back(w.g.hero().y);
                out->push_back(w.g.hero().floor);
            }
        }
    }
    check(first == second && first.size() == 3600, fmt("zweimal dieselbe Spur: %zu Werte", first.size()));
}

// The place where the hero ran to and fro for ever (29_feuer, SAC-6743). The search of the exe takes the long way round
// from cell 787,4774 (corner fault at 0x4FB025), so he turns each time it is repeated at the first point (0x4F6426).
// The original turns as well, but gets free: it passes a point only with a step longer than the way to it (0x5954CD).
SACRED_TEST_DATA(walk_to_and_fro) {
    Walker w(game_dir);
    const auto order = [&w](double x, double y, double tick) {
        w.at(x, y, 0);
        game::Hero h = w.g.hero();
        h.tick = tick;
        w.g.restore(h, w.g.building_states());
        return w.g.walk_to(42042.62, 255634.14, 0);
    };

    // Every search of one run of the original at 60 frames per second: frame and place.
    struct Search {
        int frame;
        double x, y;
    };
    const Search original[] = {{12, 42266, 256226},  {24, 42261, 256285},  {42, 42290, 256226},  {60, 42315, 256143},
                               {78, 42315, 256055},  {90, 42315, 255995},  {102, 42311, 255936}, {114, 42292, 255881},
                               {132, 42230, 255819}, {150, 42152, 255788}, {168, 42120, 255709}};
    check(order(42261, 256280, 5 / 60.0), "a way from the place of the original");
    size_t searches = 0;
    for (int frame = 0; frame < 300 && w.g.hero().gait != game::Gait::Stand; ++frame) {
        const double age = w.g.hero().search_age, x = w.g.hero().x, y = w.g.hero().y;
        w.g.update(1.0 / 60 + 1e-6);
        if (w.g.hero().search_age >= age || w.g.hero().gait == game::Gait::Stand) continue;
        if (searches < std::size(original)) {
            const Search& o = original[searches];
            check(frame == o.frame && std::hypot(x - o.x, y - o.y) < 2,
                  fmt("search %zu in frame %d at %.0f,%.0f (original %d at %.0f,%.0f)", searches, frame, x, y, o.frame,
                      o.x, o.y));
        }
        ++searches;
    }
    check(searches == std::size(original), fmt("%zu searches like the original", searches));

    // From anywhere around the cell, at any point of the world tick: he arrives, whatever the frame rate.
    for (const int fps : {25, 30, 60, 73, 100, 144, 240}) {
        int runs = 0, stuck = 0;
        for (int i = 0; i < 250; ++i) {
            const int ox = (i / 50 - 2) * 10, oy = (i / 10 % 5 - 2) * 10;
            order(game::cell_center_units(787) + ox, game::cell_center_units(4775) + oy, i % 10 * 0.01);
            for (int f = 0; f < 15 * fps && w.g.hero().gait != game::Gait::Stand; ++f) w.g.update(1.0 / fps);
            ++runs;
            stuck += w.g.hero().gait != game::Gait::Stand;
        }
        check(stuck == 0, fmt("%d frames per second: %d of %d still run after 15 s", fps, stuck, runs));
    }
}
