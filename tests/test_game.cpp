// Spiel und Darstellung (Meilenstein 3 und 6) gegen die echten Spieldaten (GOG 2.28): Startposition, Begehbarkeit
// im Startgebiet, Wegsuche, Bildschirm <-> Zelle, Laufen, Nachladen der Sektoren mit begrenztem Speicher,
// Verdeckung des Helden, Bild über den Renderer gegen die Software-Darstellung von engine/world und
// Direct3D 9 gegen Software. Zahlen und Herkunft in docs/module-game.md.
#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "game/clock.h"
#include "game/game.h"
#include "game/path.h"
#include "game/start.h"
#include "game/terrain.h"
#include "game/test_script.h"
#include "gfx/renderer.h"
#include "gfx/soft_renderer.h"
#include "model/mdl.h"
#include "platform/window.h"
#include "scene/scene_model.h"
#include "scene/streamer.h"
#include "scene/world_scene.h"
#include "world/world.h"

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

double seconds_since(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

int max_channel_diff(uint32_t a, uint32_t b) {
    int m = 0;
    for (int s = 0; s < 24; s += 8) m = (std::max)(m, std::abs(int((a >> s) & 255) - int((b >> s) & 255)));
    return m;
}

bool adjacent(const game::CellPos& a, const game::CellPos& b) {
    return std::abs(a.x - b.x) <= 1 && std::abs(a.y - b.y) <= 1 && !(a.x == b.x && a.y == b.y);
}

// Prüft einen Weg: Nachbarschaft, Begehbarkeit auf der Ebene vor dem Schritt, keine Ecke geschnitten.
bool path_valid(game::Terrain& t, const game::CellPos& start, const game::Path& p) {
    game::CellPos cur = start;
    for (const game::CellPos& c : p.cells) {
        if (!adjacent(cur, c) && cur.floor == c.floor) return false;
        if (!t.walkable(c.x, c.y, cur.floor) && !t.walkable(c.x, c.y, c.floor)) return false;
        if (c.x != cur.x && c.y != cur.y && (!t.walkable(c.x, cur.y, cur.floor) || !t.walkable(cur.x, c.y, cur.floor)))
            return false;
        cur = c;
    }
    return true;
}

// Held wie in app/preview_game.cpp: Modell SERAPHIM mit der Bewegung eines Platzes.
struct HeroFixture {
    std::unique_ptr<ModelPak> pak;
    std::unique_ptr<scene::SceneModel> model;
    TextureLookup lookup;
    explicit HeroFixture(const Vfs& vfs, const TextureArchive& tex, int slot = 1) {
        pak = std::make_unique<ModelPak>(vfs.require("PAK/models.pak"));
        const int mi = pak->find("SERAPHIM");
        const MdlEntry& e = pak->entry(uint32_t(mi));
        const std::vector<uint8_t> grn = pak->read_grn(uint32_t(mi));
        model = std::make_unique<scene::SceneModel>(parse_grn(ByteView(grn.data(), grn.size())), e.scale[0]);
        const int m = pak->motion_entry(e.slots[size_t(slot)]);
        if (m > 0) {
            const std::vector<uint8_t> d = pak->read_grn(uint32_t(m));
            model->set_motion(std::make_shared<GrnFile>(parse_grn(ByteView(d.data(), d.size()))));
        }
        model->pose(0.3f);
        lookup.add_archive(&tex);
    }
};

scene::SceneObject hero_object(HeroFixture& h, game::Terrain& t, const game::View& view, const game::CellPos& c,
                               scene::TexturePages& pages) {
    const double ux = game::cell_center_units(c.x), uy = game::cell_center_units(c.y);
    const double fx = game::units_to_px_x(ux, uy), fy = game::units_to_px_y(ux, uy);
    const double hh = t.stand_height(ux, uy, c.floor);
    scene::SceneObject o;
    o.cx = c.x;
    o.cy = c.y;
    o.draw = [&h, &pages, view, fx, fy, hh](Renderer& r) {
        h.model->draw(r, view, fx, fy, hh, 0.447, 0.894, h.lookup, pages);
    };
    return o;
}

// Bild eines Ausschnitts über die Szene in einen Renderer.
Image render_scene(Renderer& r, const WorldData& world, game::SectorStore& store, const game::View& view,
                   const std::vector<scene::SceneObject>& objects, scene::TexturePages* pages_in = nullptr,
                   bool statics = true) {
    std::unique_ptr<scene::TexturePages> own;
    scene::TexturePages* pages = pages_in;
    if (!pages) {
        own = std::make_unique<scene::TexturePages>(r, world.textures, 512);
        pages = own.get();
    }
    scene::WorldScene sc(r, world, store, *pages, nullptr);
    sc.prefetch_margin = 0;
    sc.draw_statics = statics;
    Image img;
    if (r.begin_frame(0xff000000u)) {
        sc.render(view, 0.0, objects);
        r.end_frame(&img);
    }

    return img;
}

}  // namespace

// Ohne Spieldaten: Umrechnungen, Zoom, Testskript.
// Weltfarbe je Uhrzeit (game/clock.h, docs/module-game.md "Tag und Nacht").
SACRED_TEST(game_daylight) {
    using game::night_level;
    using game::world_light;
    const auto at = [](int h, int m) { return world_light(h * 60 + m); };
    check(night_level(199) == 255 && night_level(200) == 255 && night_level(320) == 0, "Morgen 03:20 bis 05:20");
    check(night_level(1220) == 0 && night_level(1340) == 255 && night_level(1341) == 255, "Abend 20:20 bis 22:20");
    check(night_level(201) == 252 && night_level(1221) == 2 && night_level(1305) == 180,
          "2,125 je Minute, abgeschnitten");
    check(at(8, 0) == 0xffffffffu && at(12, 0) == 0xffffffffu && at(5, 20) == 0xffffffffu, "Tag weiß");
    check(at(21, 0) == 0xffffffffu, "früher Abend noch weiß: Nachtfarbe plus 255 - 85 gesättigt");
    check(at(21, 45) == 0xffb3b3b5u, "21:45: (179, 179, 181)");
    check(at(23, 30) == 0xff68686au && at(0, 0) == 0xff68686au && at(3, 19) == 0xff68686au, "Nacht (104, 104, 106)");
    check(at(4, 0) == 0xffbdbdbfu, "04:00: Stufe 170, (189, 189, 191)");
    check(world_light(game::kMinutesPerDay + 12 * 60 + 0.5) == 0xffffffffu &&
              world_light(2.0 * game::kMinutesPerDay + 23 * 60) == 0xff68686au,
          "über mehrere Tage");
}

SACRED_TEST(game_coords) {
    int bad = 0;
    for (int i = 0; i < 1000; ++i) {
        const double ux = 1000.0 + i * 37.3, uy = 5000.0 - i * 11.7;
        double bx = 0, by = 0;
        game::px_to_units(game::units_to_px_x(ux, uy), game::units_to_px_y(ux, uy), bx, by);
        if (std::fabs(bx - ux) > 1e-6 || std::fabs(by - uy) > 1e-6) ++bad;
    }
    check(bad == 0, "Welteinheiten -> Weltpixel -> Welteinheiten ohne Fehler (1.000 Punkte)");
    // Zellmitte liegt auf der Rautenmitte von engine/world.
    const double cx = game::cell_center_units(3237), cy = game::cell_center_units(2520);
    check(std::fabs(game::units_to_px_x(cx, cy) - cell_world_x(3237, 2520)) < 1e-6 &&
              std::fabs(game::units_to_px_y(cx, cy) - cell_world_y(3237, 2520)) < 1e-6,
          "Zellmitte = Rautenmitte (48 (cx - cy), 24 (cx + cy) + 24)");
    double a = 0, b = 0;
    game::grid_dir_to_model(1, 1, a, b);  // nach unten auf dem Bildschirm = zum Betrachter
    check(std::fabs(a) < 1e-9 && std::fabs(b - 1) < 1e-9, "Richtung (1, 1) im Raster zeigt zum Betrachter");
    game::grid_dir_to_model(1, -1, a, b);
    check(std::fabs(a - 1) < 1e-9 && std::fabs(b) < 1e-9, "Richtung (1, -1) im Raster zeigt nach rechts");
    check(game::default_zoom(720) == 1 && game::default_zoom(1080) == 1 && game::default_zoom(1440) == 1 &&
              game::default_zoom(2160) == 2,
          "Vorgabezoom: 720p/1080p/1440p 1, 2160p 2");
    const auto steps = game::parse_test_script("t=500:cell 3240,2520; +1500:shot a.bmp; walk 1 2 1; +200:quit");
    check(steps.size() == 4 && steps[0].time_ms == 500 && steps[1].time_ms == 2000 && steps[2].time_ms == 2000 &&
              steps[3].time_ms == 2200 && steps[1].text == "a.bmp" && steps[2].count == 3 && steps[2].v[2] == 1,
          "Testskript: Zeiten, Werte, Dateiname");
    bool threw = false;
    try {
        game::parse_test_script("t=1:fly 1 2");
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "Testskript: unbekannter Befehl wirft");
    game::TestScriptPlayer pl(steps);
    check(pl.due(499).empty() && pl.due(500).size() == 1 && pl.due(2000).size() == 2 && !pl.done() &&
              pl.due(5000).size() == 1 && pl.done(),
          "Testskript: Schritte werden einmal und rechtzeitig fällig");
}

// The cell of a position rounds down, also left of and above cell 0 (0x6224E0).
SACRED_TEST(game_unit_to_cell) {
    const double cell = game::kCellUnits;
    const struct {
        double units;
        int want;
        const char* what;
    } cases[] = {{0.0, 0, "origin"},
                 {cell - 1e-9, 0, "just below the edge of cell 1"},
                 {cell, 1, "on the edge of cell 1"},
                 {game::cell_center_units(3236), 3236, "centre of a cell of the start area"},
                 {-1e-9, -1, "just left of the origin"},
                 {-cell, -1, "on the edge of cell -1"},
                 {-cell - 1e-9, -2, "just past the edge of cell -1"},
                 // int(cells) is defined down to INT_MIN - 1 exclusive, one cell less would overflow. Further out
                 // the conversion itself is undefined (UBSan float-cast-overflow), so no case goes there.
                 {(double(INT_MIN) - 0.5) * cell, INT_MIN, "half a cell past the lowest int"}};
    for (const auto& c : cases) {
        const int got = game::unit_to_cell(c.units);
        check(got == c.want,
              std::string("unit_to_cell, ") + c.what + ": " + std::to_string(got) + ", want " + std::to_string(c.want));
    }
}

SACRED_TEST_DATA(game_start) {
    const Vfs vfs(game_dir, "");
    const game::StartPosition s = game::read_start_position(path_join(game_dir, "bin/TYPE_NPC_SERAPHIM"));
    check(s.found && s.x == 3236 && s.y == 2511 && s.floor == 1,
          fmt("Startskript der Seraphim: StartPosition (%d, %d, Ebene %d) in %.2f s", s.x, s.y, s.floor, s.seconds));
    const game::HeroSetup h = game::load_hero_setup(vfs, 1);
    check(h.ok && h.hero_class == 1 && h.run_table == 180 && std::fabs(h.game_speed - 1.25) < 1e-6 &&
              h.run_speed == 296.0 && h.walk_speed == 115.0 && std::fabs(h.clip_rate - 1.65) < 1e-9,
          fmt("Hero01.ptx: Klasse %u, Laufen %u, GameSpeed %.2f -> %.0f Einheiten/s (Original: 296), Takt "
              "%.3f",
              h.hero_class, h.run_table, h.game_speed, h.run_speed, h.clip_rate));
}

SACRED_TEST_DATA(game_terrain) {
    const Vfs vfs(game_dir, "");
    game::SectorStore store(vfs);
    game::Terrain t(store);
    // Start auf Stockwerk 1 des Klosters (docs/re/movement.md: "the Seraphim's start on the chapel's floor 1").
    const game::BuildingRef b = t.building(3236, 2511);
    check(b.valid && t.floor_count(b) >= 1, fmt("Gebäude an der Startzelle: Static %u, Anker %d,%d, %d Stockwerke",
                                                b.index, b.anchor_x, b.anchor_y, t.floor_count(b)));
    bool has = false;
    const Cell* fc = t.floor_cell(b, 1, 3236, 2511, &has);
    check(has && fc && game::Terrain::cell_walkable(fc), "Startzelle auf Stockwerk 1 begehbar");
    const Cell* g = t.ground(3236, 2511);
    check(g && (g->ground & 15) == 1 && !t.walkable(3236, 2511, 0),
          "Startzelle auf dem Boden: Masse des Klosters (Halbbyte 1), nicht begehbar");
    // Kapelle: Eingang (3237, 2519), (3238, 2519) Halbbyte 9, davor Ausgänge (3237..3239, 2520) Halbbyte 10.
    const Cell* e1 = t.ground(3237, 2519);
    const Cell* e2 = t.ground(3238, 2519);
    check(e1 && e2 && (e1->ground & 15) == 9 && (e2->ground & 15) == 9 && (e1->flags & 1),
          "Eingang der Kapelle (3237, 2519) und (3238, 2519): Halbbyte 9 auf Gebäudezellen");
    int exits = 0;
    for (int x = 3237; x <= 3239; ++x) {
        const Cell* c = t.level_cell(x, 2520, 1);
        if (c && (c->ground & 15) == 10) ++exits;
    }
    check(exits == 3, fmt("Ausgänge vor der Tür auf Stockwerk 1: %d von 3", exits));
    // Begehbarkeit im Startsektor: Anteile und Hauswände.
    const game::SectorData* s = store.get(50, 39);
    int walk = 0, mass = 0, wall = 0;
    for (const Cell& c : s->ls.sector.cells) {
        const int nib = c.ground & 15;
        if (nib == 1)
            ++mass;
        else if (nib == 2)
            ++wall;
        if (game::Terrain::cell_walkable(&c)) ++walk;
    }
    check(walk > 2000 && walk < 4000 && mass > 100 && wall > 50,
          fmt("Startsektor 50,39: %d von 4.096 Zellen begehbar, %d Masse (1), %d Mauer/Zaun (2)", walk, mass, wall));
    // Haus in 50,40 (docs/re/movement.md): Masse mit Tür (3256, 2578, Flags 5), Inneres auf Stockwerk 1.
    const Cell* door = t.ground(3256, 2578);
    int house_mass = 0;
    for (int y = 2568; y < 2580; ++y)
        for (int x = 3249; x < 3261; ++x) {
            const Cell* c = t.ground(x, y);
            if (c && (c->ground & 15) == 1 && !t.walkable(x, y, 0)) ++house_mass;
        }
    check(door && (door->flags & 5) == 5 && house_mass > 40,
          fmt("Haus in 50,40: Tür mit Flags 5, %d Zellen Hauswand/Masse nicht begehbar", house_mass));
    // Standhöhe und gezeichnete Höhe: zweite Eckhöhen * 2,5 Modelleinheiten; Verhältnis zur ersten Eckhöhe.
    std::vector<double> ratio;
    for (int y = 0; y < 4; ++y)
        for (const game::SectorData* sd : {store.get(50, 39), store.get(50, 40)})
            for (const Cell& c : sd->ls.sector.cells)
                for (int k = 0; k < 4; ++k)
                    if (c.height2[k] != 0 && (c.ground & 15) != 1 && (c.ground & 15) != 2 && y == 0)
                        ratio.push_back(double(c.height[k]) / c.height2[k]);
    std::sort(ratio.begin(), ratio.end());
    const double med = ratio.empty() ? 0 : ratio[ratio.size() / 2];
    std::printf("     erste/zweite Eckhöhe: Median %.2f über %zu Ecken (2,5 * 1,717 = 4,29 Pixel je Einheit)\n", med,
                ratio.size());
    check(med > 3 && med < 7, fmt("Eckhöhen: erste / zweite im Median %.2f (Pixel je Einheit der zweiten)", med));
}

SACRED_TEST_DATA(game_path) {
    const Vfs vfs(game_dir, "");
    game::SectorStore store(vfs);
    game::Terrain t(store);
    // Aus der Kapelle (Stockwerk 1) hinaus auf den Platz.
    const game::CellPos start{3236, 2511, 1}, out{3237, 2527, 0};
    auto t0 = std::chrono::steady_clock::now();
    const game::Path p = game::find_path(t, start, out);
    const double secs = seconds_since(t0);
    const bool reaches = p.found && !p.partial && !p.cells.empty() && p.cells.back().x == out.x &&
                         p.cells.back().y == out.y && p.cells.back().floor == 0;
    check(reaches && path_valid(t, start, p),
          fmt("Kapelle -> Platz: %zu Zellen, %d Knoten, %.2f ms, Ebene am Ende %d", p.cells.size(), p.expanded,
              secs * 1000.0, p.cells.empty() ? -1 : p.cells.back().floor));
    bool via_door = false;
    for (const game::CellPos& c : p.cells)
        if (c.y == 2519 && (c.x == 3237 || c.x == 3238)) via_door = true;
    check(via_door, "Weg führt durch die Tür der Kapelle (3237/3238, 2519)");
    // Hindernis: vom Platz vor der Kapelle in den Garten nordöstlich, die gerade Linie läuft durch das Kloster.
    const game::CellPos a{3237, 2527, 0}, goal{3244, 2506, 0};
    check(t.walkable(goal.x, goal.y, 0), "Garten (3244, 2506) auf dem Boden begehbar");
    check(!game::straight_line(t, a, goal, nullptr), "gerade Linie Platz -> Garten ist versperrt");
    const game::Path q = game::find_path(t, a, goal);
    const bool qok = q.found && !q.partial && !q.straight && path_valid(t, a, q) && !q.cells.empty() &&
                     q.cells.back().x == goal.x && q.cells.back().y == goal.y;
    check(qok, fmt("Platz -> Garten um das Kloster herum: %zu Zellen (Luftlinie %d), %d Knoten", q.cells.size(),
                   (std::max)(std::abs(goal.x - a.x), std::abs(goal.y - a.y)), q.expanded));
    // Kein Weg in eine Mauer: Teilweg in die Nähe oder keiner.
    const game::Path w = game::find_path(t, a, game::CellPos{3236, 2511, 0});
    check(!w.found || w.partial, "Ziel in der Masse des Klosters (Boden): nur Teilweg");
    // Gerade Linie auf freier Fläche.
    // Gerade Wege: von (3237, 2527) in 16 Richtungen 6 Zellen weit; wo die Linie frei ist, nimmt die Suche sie.
    int straight = 0, valid = 0;
    for (int k = 0; k < 16; ++k) {
        const double ang = k * 3.14159265358979 / 8;
        const game::CellPos to{a.x + int(std::lround(6 * std::cos(ang))), a.y + int(std::lround(6 * std::sin(ang))), 0};
        const game::Path s = game::find_path(t, a, to);
        if (s.found && s.straight) {
            ++straight;
            if (path_valid(t, a, s) && s.cells.back().x == to.x && s.cells.back().y == to.y) ++valid;
        }
    }
    check(straight >= 4 && valid == straight, fmt("freie Fläche: %d von 16 Richtungen gerade, alle gültig", straight));
    // Weit entfernt: Teilziel entlang der Linie (höchstens 27 Zellen).
    const game::Path distant = game::find_path(t, a, game::CellPos{3400, 2527, 0});
    check(distant.found && distant.leg && std::abs(distant.goal.x - a.x) <= 27,
          fmt("Ziel 163 Zellen entfernt: Teilziel bei %d,%d", distant.goal.x, distant.goal.y));
}

SACRED_TEST_DATA(game_view) {
    const Vfs vfs(game_dir, "");
    game::SectorStore store(vfs);
    game::Terrain t(store);
    game::View v;
    v.width = 1920;
    v.height = 1080;
    for (double zoom : {1.0, 2.0}) {
        v.zoom = zoom;
        v.center_on_units(game::cell_center_units(3237), game::cell_center_units(2530));
        int tried = 0, exact = 0;
        for (int cy = 2520; cy < 2545; ++cy)
            for (int cx = 3225; cx < 3250; ++cx) {
                if (!t.walkable(cx, cy, 0)) continue;
                double sx = 0, sy = 0;
                game::cell_to_screen(t, v, cx, cy, 0, sx, sy);
                if (sx < 0 || sy < 0 || sx >= v.width || sy >= v.height) continue;
                ++tried;
                game::CellPos c;
                if (game::screen_to_cell(t, v, sx, sy, 0, c) && c.x == cx && c.y == cy) ++exact;
            }
        check(tried > 200 && exact * 100 >= tried * 97,
              fmt("Zoom %.0f: Zelle -> Bildpunkt -> Zelle bei %d von %d begehbaren Zellen gleich", zoom, exact, tried));
    }
    // Hügel: Zellen mit Höhe, der Bildpunkt der angehobenen Mitte führt zurück auf die Zelle.
    int tried = 0, exact = 0;
    v.zoom = 1;
    for (int sy0 = 37; sy0 <= 41; ++sy0)
        for (int sx0 = 48; sx0 <= 52; ++sx0) {
            const game::SectorData* sd = store.get(sx0, sy0);
            if (!sd) continue;
            for (int i = 0; i < 4096; i += 7) {
                const Cell& c = sd->ls.sector.cells[size_t(i)];
                if (!game::Terrain::cell_walkable(&c) || c.height[0] + c.height[1] + c.height[2] + c.height[3] < 40)
                    continue;
                const int cx = sx0 * 64 + i % 64, cy = sy0 * 64 + i / 64;
                v.center_on_units(game::cell_center_units(cx), game::cell_center_units(cy));
                double sx = 0, sy = 0;
                game::cell_to_screen(t, v, cx, cy, 0, sx, sy);
                game::CellPos r;
                ++tried;
                if (game::screen_to_cell(t, v, sx, sy, 0, r) && r.x == cx && r.y == cy) ++exact;
            }
        }
    check(tried > 20 && exact * 100 >= tried * 90,
          fmt("angehobene Zellen (Höhe >= 10 im Mittel): %d von %d zurück auf dieselbe Zelle", exact, tried));
}

SACRED_TEST_DATA(game_walk) {
    const Vfs vfs(game_dir, "");
    game::SectorStore store(vfs);
    game::Terrain t(store);
    const game::HeroSetup setup = game::load_hero_setup(vfs, 1);
    game::HeroConfig cfg;
    cfg.run_speed = setup.run_speed;
    cfg.clip_rate = setup.clip_rate;
    game::Game g(t, cfg);
    g.place_hero(game::CellPos{3236, 2511, 1});
    const uint32_t monastery = g.hero().building;
    check(monastery != 0 && g.building_state(monastery) == 2, "Start im Kloster: Gebäudezustand 2 (Stockwerk 1)");
    check(g.walk_to_cell(game::CellPos{3237, 2527, 0}), "Laufbefehl aus der Kapelle");
    double time = 0;
    bool saw_floor0 = false;
    while (g.hero().gait == game::Gait::Run && time < 20) {
        g.update(1.0 / 60.0);
        time += 1.0 / 60.0;
        if (g.hero().floor == 0) saw_floor0 = true;
    }
    const game::Hero& h = g.hero();
    check(h.cell_x() == 3237 && h.cell_y() == 2527 && h.floor == 0 && saw_floor0,
          fmt("angekommen bei %d,%d Ebene %d nach %.2f s", h.cell_x(), h.cell_y(), h.floor, time));
    check(g.building_state(monastery) == 1, "draußen: Gebäudezustand wieder 1 (Ausgang)");
    const double speed = h.distance / time;
    check(std::fabs(speed - cfg.run_speed) < cfg.run_speed * 0.03,
          fmt("Tempo %.1f Einheiten/s (eingestellt %.0f, %.1f Zellen/s)", speed, cfg.run_speed,
              speed / game::kCellUnits));
    // Zurück hinein: Eingang setzt wieder 2.
    g.walk_to_cell(game::CellPos{3236, 2513, 1});
    for (int i = 0; i < 1200 && g.hero().gait == game::Gait::Run; ++i) g.update(1.0 / 60.0);
    check(g.hero().floor == 1 && g.building_state(monastery) == 2,
          fmt("wieder hinein: Ebene %d, Zustand %u", g.hero().floor, g.building_state(monastery)));
}

SACRED_TEST_DATA(game_streaming) {
    const Vfs vfs(game_dir, "");
    game::SectorStore store(vfs, 24);
    size_t worst_size = 0, worst_bytes = 0;
    auto t0 = std::chrono::steady_clock::now();
    // 40 Sektoren nach Osten durchs Land, je 3 x 3 um die Kamera.
    for (int x = 20; x < 60; ++x) {
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) store.get(x + dx, 39 + dy);
        store.trim(x - 1, 38, x + 1, 40);
        store.tick();
        worst_size = (std::max)(worst_size, store.size());
        worst_bytes = (std::max)(worst_bytes, store.bytes());
    }
    check(
        worst_size <= 24 && store.evicted() > 50,
        fmt("40 Sektoren durchquert: höchstens %zu Sektoren geladen (Grenze 24), %llu freigegeben, %.1f MB höchstens, "
            "%.2f s",
            worst_size, static_cast<unsigned long long>(store.evicted()), worst_bytes / 1048576.0, seconds_since(t0)));
    check(worst_bytes < 24u * 2u * 1048576u, "Speicher der Sektoren bleibt unter 48 MB");
    // get() remembers its last hit: freeing that sector must forget it.
    game::SectorStore one(vfs, 0);
    const game::SectorData* first = one.get(50, 39);
    check(first && one.get(50, 39) == first && one.peek(50, 39) == first, "same sector twice without a second load");
    one.trim(0, 0, 0, 0);
    check(!one.peek(50, 39) && one.get(50, 39) && one.sync_loads() == 2, "a freed sector is loaded again");
    // Hintergrundfaden: Sektoren und Texturen kommen an.
    scene::Streamer st(vfs);
    game::SectorStore s2(vfs, 64);
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) st.request_sector(50 + dx, 39 + dy);
    st.request_texture(14942);
    int sectors = 0, textures = 0;
    t0 = std::chrono::steady_clock::now();
    while ((sectors < 9 || textures < 1) && seconds_since(t0) < 30) {
        scene::Streamer::SectorResult r;
        while (st.pop_sector(r))
            if (r.data && s2.insert(r.x, r.y, r.data)) ++sectors;
        scene::Streamer::TextureResult tr;
        while (st.pop_texture(tr))
            if (tr.index == 14942 && tr.image.width > 0) ++textures;
    }
    check(sectors == 9 && textures == 1 && s2.sync_loads() == 0,
          fmt("Hintergrund: %d Sektoren und %d Textur in %.2f s, ohne sofortiges Laden", sectors, textures,
              seconds_since(t0)));
    const game::SectorData* d = s2.peek(50, 39);
    check(d && d->ls.sector.key.id == 2579 && d->layers.size() > 1,
          fmt("Startsektor aus dem Hintergrund: Kennung %u, %zu Lagenköpfe", d ? d->ls.sector.key.id : 0,
              d ? d->layers.size() : 0));
}

SACRED_TEST_DATA(game_render) {
    const Vfs vfs(game_dir, "");
    WorldData world(vfs);
    game::SectorStore store(vfs);
    game::Terrain t(store);
    const int w = 960, h = 540;
    game::View v;
    v.width = w;
    v.height = h;
    v.zoom = 1;
    v.center_on_units(game::cell_center_units(3237), game::cell_center_units(2527));
    // Bezug: Software-Darstellung von engine/world an derselben Stelle.
    WorldRenderer ref(world);
    Image ref_img(w, h);
    ref.render(ref_img, v.cam_x, v.cam_y, 0.0, 1.0);
    SoftRenderer soft(w, h);
    scene::TexturePages soft_pages(soft, world.textures, 512);
    scene::WorldScene sc(soft, world, store, soft_pages, nullptr);
    sc.prefetch_margin = 0;
    Image soft_img;
    auto t0 = std::chrono::steady_clock::now();
    soft.begin_frame(0xff000000u);
    sc.render(v, 0.0, {});
    soft.end_frame(&soft_img);
    const double soft_s = seconds_since(t0);
    const RenderStats& rs = ref.stats();
    const scene::SceneStats& ss = sc.stats();
    bool lists_equal = true;
    for (int i = 0; i < 5; ++i) lists_equal = lists_equal && rs.list_counts[i] == ss.list_counts[i];
    check(lists_equal && rs.missing_sprites == ss.missing_sprites,
          fmt("Listen wie engine/world: %d/%d/%d/%d/%d Einträge", ss.list_counts[0], ss.list_counts[1],
              ss.list_counts[2], ss.list_counts[3], ss.list_counts[4]));
    int off = 0, worst = 0;
    long long sum = 0;
    for (size_t i = 0; i < ref_img.pixels.size(); ++i) {
        const int d = max_channel_diff(ref_img.pixels[i], soft_img.pixels[i]);
        sum += d;
        worst = (std::max)(worst, d);
        if (d > 8) ++off;
    }
    check(off * 100 < int(ref_img.pixels.size()) * 2,
          fmt("Szene (Software-Renderer) gegen engine/world: %d von %zu Pixeln weichen um mehr als 8 ab (%.2f %%), "
              "mittlere Abweichung %.2f, Bild in %.2f s",
              off, ref_img.pixels.size(), 100.0 * off / ref_img.pixels.size(), double(sum) / ref_img.pixels.size(),
              soft_s));
    if (const char* out = std::getenv("SACRED_TEST_SHOTS")) {
        save_bmp(path_join(out, "game-ref-world.bmp"), ref_img);
        save_bmp(path_join(out, "game-ref-scene-soft.bmp"), soft_img);
    }

    // Held und Direct3D 9 gegen Software am selben Ausschnitt.
    HeroFixture hero(vfs, world.textures, 40);
    const game::CellPos hc{3237, 2527, 0};
    if (!hardware_renderer_available()) {
        check(true, "Direct3D 9 fehlt: Vergleich übersprungen");
        return;
    }
    Window window("sacred_test game", w, h, false);
    DisplaySettings ds;
    ds.width = w;
    ds.height = h;
    ds.vsync = false;
    std::string why;
    std::unique_ptr<Renderer> d3d = create_hardware_renderer(window, ds, &why);
    if (!d3d) {
        check(true, "kein D3D9-Gerät (" + why + "): Vergleich übersprungen");
        return;
    }
    scene::TexturePages d3d_pages(*d3d, world.textures, 512);
    Image a, b;
    {
        std::vector<scene::SceneObject> objs{hero_object(hero, t, v, hc, d3d_pages)};
        scene::WorldScene s1(*d3d, world, store, d3d_pages, nullptr);
        s1.prefetch_margin = 0;
        d3d->begin_frame(0xff000000u);
        s1.render(v, 0.0, objs);
        d3d->end_frame(&a);
    }
    {
        std::vector<scene::SceneObject> objs{hero_object(hero, t, v, hc, soft_pages)};
        soft.begin_frame(0xff000000u);
        sc.render(v, 0.0, objs);
        soft.end_frame(&b);
    }
    check(a.width == w && b.width == w, "Bilder ausgelesen");
    if (a.width != b.width || a.height != b.height) return;
    off = 0;
    worst = 0;
    for (size_t i = 0; i < a.pixels.size(); ++i) {
        const int d = max_channel_diff(a.pixels[i], b.pixels[i]);
        worst = (std::max)(worst, d);
        if (d > 8) ++off;
    }
    check(off * 1000 < int(a.pixels.size()) * 5,
          fmt("Direct3D 9 gegen Software mit Held: %d von %zu Pixeln weichen um mehr als 8 ab (%.3f %%)", off,
              a.pixels.size(), 100.0 * off / a.pixels.size()));
    if (const char* out = std::getenv("SACRED_TEST_SHOTS")) {
        save_bmp(path_join(out, "game-cmp-d3d9.bmp"), a);
        save_bmp(path_join(out, "game-cmp-soft.bmp"), b);
    }
}

// Verdeckung: der Held hinter einem Haus oder Baum (spätere Zeile) wird von dessen Sprite bedeckt, auf freier Fläche
// nicht. Sucht im Startgebiet eine Zelle, an der mehr als die Hälfte des Helden verdeckt ist.
SACRED_TEST_DATA(game_occlusion) {
    const Vfs vfs(game_dir, "");
    WorldData world(vfs);
    game::SectorStore store(vfs);
    game::Terrain t(store);
    HeroFixture hero(vfs, world.textures, 1);
    const int w = 400, h = 300;
    SoftRenderer soft(w, h);
    scene::TexturePages pages(soft, world.textures, 512);
    auto visible = [&](const game::CellPos& c, int* total) {
        game::View v;
        v.width = w;
        v.height = h;
        v.center_on_units(game::cell_center_units(c.x), game::cell_center_units(c.y));
        v.cam_y -= 80;
        std::vector<scene::SceneObject> objs{hero_object(hero, t, v, c, pages)};
        const Image with = render_scene(soft, world, store, v, objs, &pages);
        const Image without = render_scene(soft, world, store, v, {}, &pages);
        // Held allein auf Schwarz: alle seine Pixel.
        Image alone;
        soft.begin_frame(0xff000000u);
        objs[0].draw(soft);
        soft.end_frame(&alone);
        int all = 0, shown = 0;
        for (size_t i = 0; i < alone.pixels.size(); ++i) {
            if ((alone.pixels[i] & 0xffffff) == 0) continue;
            ++all;
            if (with.pixels[i] != without.pixels[i]) ++shown;
        }
        *total = all;
        return all ? double(shown) / all : 0.0;
    };
    int total = 0;
    const double open = visible(game::CellPos{3237, 2527, 0}, &total);
    check(total > 500 && open > 0.95,
          fmt("freier Platz (3237, 2527): %.0f %% von %d Heldenpixeln sichtbar", open * 100, total));
    // Kandidaten: begehbare Bodenzellen, hinter denen (größeres cx + cy) ein Haus oder Baum steht.
    game::CellPos found{0, 0, 0};
    double best = 1;
    int tried = 0;
    for (int cy = 2520; cy < 2580 && best > 0.4; cy += 1)
        for (int cx = 3225; cx < 3275 && best > 0.4; cx += 1) {
            if (!t.walkable(cx, cy, 0)) continue;
            bool tall = false;
            for (int k = 1; k <= 2 && !tall; ++k) {
                const Cell* c = t.ground(cx + k, cy + k);
                if (c && ((c->ground & 15) == 1 || (c->flags & 1))) tall = true;
            }
            if (!tall) continue;
            ++tried;
            int n = 0;
            const double vis = visible(game::CellPos{cx, cy, 0}, &n);
            if (n > 500 && vis < best) {
                best = vis;
                found = game::CellPos{cx, cy, 0};
            }
            if (tried > 60) break;
        }
    std::printf("     verdeckte Stelle: Zelle %d,%d, %.0f %% sichtbar (%d Kandidaten)\n", found.x, found.y, best * 100,
                tried);
    check(best < 0.6, fmt("Held hinter einem Gebäude bei %d,%d: nur %.0f %% sichtbar", found.x, found.y, best * 100));
}

// Durchsichtige Bäume: ohne Spieldaten die Alphawerte, wie sie am laufenden Original abgelesen sind (OpenSacred
// docs/re/drawing.md "The trees about the heroes": TransSize 190, TransValu 50).
SACRED_TEST(game_tree_fade_math) {
    const auto at = [](float d, float k) { return scene::tree_fade_alpha(d, 190, 50, k); };
    check(at(0, 0) == 50 && at(22, 0) == 73 && at(34, 0) == 86 && at(59, 0) == 113 && at(190, 0) == 255 &&
              at(400, 0) == 255,
          "k = 0: 50 am Punkt, 73 bei 22 Pixeln, 86 bei 34, 113 bei 59, ganz ab 190");
    check(at(0, 0.8f) == 9 && at(190, 0.8f) >= 214 && at(190, 0.8f) <= 215, "k = 0,8: 9 am Punkt, 214 am Rand");
}

// Ein Held hinter Fichten (3476, 2784): ohne Durchsicht verdeckt, mit ihr zu sehen.
SACRED_TEST_DATA(game_tree_fade) {
    const Vfs vfs(game_dir, "");
    WorldData world(vfs);
    game::SectorStore store(vfs);
    game::Terrain t(store);
    HeroFixture hero(vfs, world.textures, 1);
    const int w = 400, h = 400;
    SoftRenderer soft(w, h);
    scene::TexturePages pages(soft, world.textures, 512);
    struct Look {
        Image with, without;
        double visible = 0;  // Anteil der Heldenpixel, durch die er das Bild ändert
        int pixels = 0;
    };
    game::View found_view;  // Blick und Punkt des letzten Aufrufs
    float found_fade_x = 0, found_fade_y = 0;
    auto look = [&](const game::CellPos& c, bool fade) {
        game::View v;
        v.width = w;
        v.height = h;
        v.center_on_units(game::cell_center_units(c.x), game::cell_center_units(c.y));
        v.cam_y -= 80;
        scene::SceneObject o = hero_object(hero, t, v, c, pages);
        const double ux = game::cell_center_units(c.x), uy = game::cell_center_units(c.y);
        o.fades = fade;
        o.fade_x = float(v.screen_x(game::units_to_px_x(ux, uy)));
        o.fade_y = float(v.screen_y(game::units_to_px_y(ux, uy)) -
                         (t.stand_height(ux, uy, 0) * game::kModelPixels * game::kViewCos + 60.8) * v.zoom);
        found_view = v;
        found_fade_x = o.fade_x;
        found_fade_y = o.fade_y;
        scene::SceneObject empty = o;  // derselbe Punkt ohne Figur: der Baum ist auch hier durchsichtig
        empty.draw = [](Renderer&) {};
        Look l;
        l.with = render_scene(soft, world, store, v, {o}, &pages);
        l.without = render_scene(soft, world, store, v, {empty}, &pages);
        Image alone;
        soft.begin_frame(0xff000000u);
        o.draw(soft);
        soft.end_frame(&alone);
        int shown = 0;
        for (size_t i = 0; i < alone.pixels.size(); ++i) {
            if ((alone.pixels[i] & 0xffffff) == 0) continue;
            ++l.pixels;
            if (max_channel_diff(l.with.pixels[i], l.without.pixels[i]) > 12) ++shown;
        }
        l.visible = l.pixels ? double(shown) / l.pixels : 0.0;
        return l;
    };
    // Die am stärksten verdeckte begehbare Zelle um die Fichten.
    game::CellPos found{0, 0, 0};
    double hidden = 1;
    for (int cy = 2776; cy <= 2796 && hidden > 0.1; cy += 2)
        for (int cx = 3468; cx <= 3488 && hidden > 0.1; cx += 2) {
            if (!t.walkable(cx, cy, 0)) continue;
            const Look l = look(game::CellPos{cx, cy, 0}, false);
            if (l.pixels > 500 && l.visible < hidden) {
                hidden = l.visible;
                found = game::CellPos{cx, cy, 0};
            }
        }
    check(hidden < 0.5,
          fmt("Held hinter Fichten bei %d,%d: ohne Durchsicht %.0f %% sichtbar", found.x, found.y, hidden * 100));
    if (found.x == 0) return;
    const Look solid = look(found, false), faded = look(found, true);
    check(faded.visible > solid.visible + 0.3 && faded.visible > 0.7,
          fmt("mit Durchsicht %.0f %% sichtbar (ohne %.0f %%)", faded.visible * 100, solid.visible * 100));
    if (const char* out = std::getenv("SACRED_TEST_SHOTS")) {
        save_bmp(path_join(out, "game-tree-solid.bmp"), solid.with);
        save_bmp(path_join(out, "game-tree-faded.bmp"), faded.with);
    }
    // Das Spiel zeichnet über Direct3D 9: Eckalpha und Alphatest müssen dort dasselbe ergeben.
    if (!hardware_renderer_available()) {
        check(true, "Direct3D 9 fehlt: Vergleich übersprungen");
        return;
    }
    Window window("sacred_test tree", w, h, false);
    DisplaySettings ds;
    ds.width = w;
    ds.height = h;
    ds.vsync = false;
    std::string why;
    std::unique_ptr<Renderer> d3d = create_hardware_renderer(window, ds, &why);
    if (!d3d) {
        check(true, "kein D3D9-Gerät (" + why + "): Vergleich übersprungen");
        return;
    }
    scene::TexturePages d3d_pages(*d3d, world.textures, 512);
    scene::SceneObject o = hero_object(hero, t, found_view, found, d3d_pages);
    o.fades = true;
    o.fade_x = found_fade_x;
    o.fade_y = found_fade_y;
    const Image hw = render_scene(*d3d, world, store, found_view, {o}, &d3d_pages);
    check(hw.width == w && hw.height == h, "Direct3D-Bild ausgelesen");
    if (hw.width != w || hw.height != h) return;
    size_t off = 0;
    for (size_t i = 0; i < hw.pixels.size(); ++i) off += max_channel_diff(hw.pixels[i], faded.with.pixels[i]) > 8;
    check(off * 1000 < hw.pixels.size() * 5,
          fmt("Direct3D 9 gegen Software mit Durchsicht: %zu von %zu Pixeln weichen um mehr als 8 ab", off,
              hw.pixels.size()));
    if (const char* out = std::getenv("SACRED_TEST_SHOTS")) save_bmp(path_join(out, "game-tree-d3d9.bmp"), hw);
}
