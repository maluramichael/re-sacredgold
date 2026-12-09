// Wirkungen der Künste und Zauber als Teilchen (engine/scene/art_fx.cpp, engine/scene/particles.cpp, #3713): Tabelle,
// Sätze, Ereignisse der Künste des Helden und Bilder vom Softwarerenderer (nicht leer, Farbe, Fläche).
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "art_fixture.h"
#include "assets/vfs.h"
#include "core/file.h"
#include "core/image.h"
#include "gfx/soft_renderer.h"
#include "scene/art_fx.h"
#include "scene/particles.h"
#include "scene/texture_pages.h"
#include "scene/world_scene.h"
#include "world/world.h"

namespace {

std::string fmt(const char* f, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, f);
    std::vsnprintf(buf, sizeof(buf), f, ap);
    va_end(ap);
    return buf;
}

using Role = game::ArtFx::Role;

game::ArtFx event(int art, Role role, double radius, uint32_t color) {
    game::ArtFx e;
    e.art = uint16_t(art);
    e.role = role;
    e.x = 1000;
    e.y = 1000;
    e.radius = radius;
    e.color = color;
    return e;
}

// Sekunden, bis kein Teilchen mehr lebt (Schritte zu 1/60 s).
double lifetime(scene::Particles& p) {
    double t = 0;
    for (int i = 1; i <= 900 && p.alive() > 0; ++i) {
        p.update(1.0 / 60.0);
        t = i / 60.0;
    }
    return t;
}

// Kennzahlen eines Bildes auf Schwarz: Pixel mit einem Kanal über der Schwelle, Summe der Kanäle, Umriss.
struct Lit {
    size_t n = 0;
    double r = 0, g = 0, b = 0;
    int x0 = 1 << 20, y0 = 1 << 20, x1 = -1, y1 = -1;
    int width() const { return n ? x1 - x0 + 1 : 0; }
    int height() const { return n ? y1 - y0 + 1 : 0; }
};

Lit measure(const Image& img, uint32_t threshold = 40) {
    Lit m;
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x) {
            const uint32_t p = img.at(x, y);
            const uint32_t r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255;
            if (std::max({r, g, b}) <= threshold) continue;
            ++m.n;
            m.r += r;
            m.g += g;
            m.b += b;
            m.x0 = std::min(m.x0, x);
            m.y0 = std::min(m.y0, y);
            m.x1 = std::max(m.x1, x);
            m.y1 = std::max(m.y1, y);
        }
    return m;
}

// Farbe der hellen Pixel: b blau, g grün, r rot, y gelb (Rot und Grün über Blau), o orange (Rot über Grün über Blau).
bool hue_is(const Lit& m, char hue) {
    switch (hue) {
        // Die Kerne addierter Funken laufen nach Weiß, deshalb nur ein kleiner Vorsprung der Farbe im Mittel.
        case 'b':
            return m.b > m.r * 1.05 && m.b >= m.g;
        case 'g':
            return m.g > m.r * 1.05 && m.g > m.b * 1.05;
        case 'r':
            return m.r > m.g * 1.05 && m.r > m.b * 1.05;
        case 'y':
            return m.r > m.b * 1.15 && m.g > m.b * 1.15;
        case 'o':
            return m.r > m.g * 1.15 && m.g > m.b * 1.15;
        default:
            return true;
    }
}

}  // namespace

namespace {

using scene::Fx;

// Jeder Satz hat Anzahl, Größe, Lebensrate, einen Namen und eine feste Farbe, wo er eine braucht.
void check_presets() {
    check(scene::fx_preset(Fx::None).count == 0, "Satz None ist leer");
    for (int i = 1; i < int(Fx::Count); ++i) {
        const Fx fx = Fx(i);
        const scene::FxPreset& p = scene::fx_preset(fx);
        check(p.count > 0 && p.size > 0 && p.life_rate < 0 && p.life_rate >= -600,
              fmt("Satz %s: Anzahl, Größe und Lebensrate (%d, %.1f, %.0f)", scene::fx_name(fx), p.count, p.size,
                  p.life_rate));
        check(scene::fx_name(fx) && scene::fx_name(fx)[0], fmt("Satz %d hat einen Namen", i));
        // Ohne feste Farbe nur die allgemeinen Sätze und die Spur des Geschosses (es hat die Farbe des Geschosses).
        check(p.rgb != 0 || fx == Fx::TrailBfg || i >= int(Fx::AuraRise),
              fmt("Satz %s hat eine feste Farbe", scene::fx_name(fx)));
    }
}

// Höllenfurcht 67: die Säulen stehen als Fläche (eigene Zeile vor den allgemeinen), die Vampirin 1034 bis 1037 hat
// den allgemeinen Satz; dazu die Treffer des Originals.
void check_special_presets() {
    const scene::ArtFxSpec* fear = scene::art_fx_spec(67);
    check(fear && fear->zone.a == Fx::FearColumn, "67: Säulen der Höllenfurcht als Fläche");
    check(scene::art_fx_spec(1034) && scene::art_fx_spec(1037) && scene::art_fx_spec(1026),
          "1026 und 1034 bis 1037 haben Sätze (allgemein)");
    // Treffer des Originals (effects.md "The hit sparks"): Anzahl und Farbe je Klasse.
    const struct {
        Fx fx;
        int count;
        uint32_t rgb;
    } hits[] = {{Fx::HitSera, 151, 0x7F7FFF},
                {Fx::HitGreenBig, 600, 0x7FFF7F},
                {Fx::HitGreen, 152, 0x7FFF7F},
                {Fx::HitVamp, 250, 0xFF7F7F},
                {Fx::HitDark, 153, 0xFFFF7F}};
    for (const auto& h : hits) {
        const scene::FxPreset& p = scene::fx_preset(h.fx);
        check(p.count == h.count && p.rgb == h.rgb && p.g == 180 && p.size == 6 && p.size_rate == -4 &&
                  p.life_rate == -200,
              fmt("%s: %d Funken, g 180, Größe 6 wird um 4 kleiner, Leben 1,275 s", scene::fx_name(h.fx), h.count));
    }
}

// Tabelle: Bereiche stimmen, besondere vor allgemeinen, jede Kunst der Seraphim hat etwas.
void check_table_entries() {
    for (size_t i = 0; i < scene::art_fx_table_size(); ++i) {
        const scene::ArtFxSpec* s = scene::art_fx_table_at(i);
        check(s && s->first <= s->last &&
                  (s->self.any() || s->there.any() || s->hit.any() || s->zone.any() || s->trail.any()),
              fmt("Eintrag %zu: Bereich und Inhalt", i));
    }
    check(scene::art_fx_spec(13) && scene::art_fx_spec(13)->there.a == Fx::LightningColumn,
          "13: Blitz vor dem Allgemeinen");
    check(scene::art_fx_spec(1071) && scene::art_fx_spec(1071)->hit.a == Fx::HitSera,
          "1071: blaue Funken beim Treffer");
    check(scene::art_fx_spec(1059) && scene::art_fx_spec(1059)->hit.a == Fx::HitGreenBig, "1059: grüne Funken (842)");
    check(scene::art_fx_spec(1074) && scene::art_fx_spec(1074)->hit.a == Fx::HitVamp, "1074: rote Funken (862)");
    check(scene::art_fx_spec(1066) && scene::art_fx_spec(1066)->hit.a == Fx::HitDark, "1066: gelbe Funken (864)");
    check(scene::art_fx_spec(1062) && scene::art_fx_spec(1062)->hit.a == Fx::HitGreen, "1062: grüne Funken (860)");
    check(scene::art_fx_spec(0) == nullptr && scene::art_fx_spec(999) == nullptr && scene::art_fx_spec(5000) == nullptr,
          "Kunst 0, 999 und 5000 haben keine Wirkung");
    for (const int id : kSeraphimArts) {
        const scene::ArtFxSpec* s = scene::art_fx_spec(id);
        check(s != nullptr, "Seraphim " + std::to_string(id) + " hat Wirkungen");
    }
    check(scene::art_draws_fx(15, game::ArtVisual::Kind::Ring) &&
              !scene::art_draws_fx(1071, game::ArtVisual::Kind::Ring) &&
              scene::art_draws_fx(1019, game::ArtVisual::Kind::Bolt) &&
              !scene::art_draws_fx(0, game::ArtVisual::Kind::Burst),
          "die Oberfläche lässt Punkte weg, wo Teilchen laufen");
}

}  // namespace

SACRED_TEST(art_fx_table) {
    check_presets();
    check_special_presets();
    check_table_entries();
}

SACRED_TEST(art_fx_systems) {
    using scene::Fx;
    scene::ArtEffects fx;
    // Treffer: Anzahl und Lebensdauer des Originals.
    struct {
        int art;
        size_t count;
    } hits[] = {{1071, 151}, {1057, 600}, {1062, 152}, {1074, 250}, {1066, 153}};
    for (const auto& h : hits) {
        scene::Particles p(3);
        check(fx.apply(p, event(h.art, Role::Hit, 0, 0xffffffffu)) == 1 && p.alive() == h.count && p.systems() == 1,
              fmt("%d: ein System mit %zu Funken", h.art, h.count));
        const double t = lifetime(p);
        check(t >= 1.1 && t <= 1.3 && p.systems() == 0, fmt("%d: weg nach 1,275 s (%.2f)", h.art, t));
    }
    // Ohne Eintrag oder mit leerer Rolle entsteht nichts; zwei Sätze zugleich beim Blitz.
    scene::Particles none(3);
    check(fx.apply(none, event(0, Role::There, 40, 0xffffffffu)) == 0 &&
              fx.apply(none, event(1071, Role::Self, 0, 0)) == 0 &&
              fx.apply(none, event(1071, Role::There, 0, 0)) == 0 && none.systems() == 0,
          "Kunst 0 und leere Rollen machen kein System");
    scene::Particles bolt(3);
    check(fx.apply(bolt, event(13, Role::There, 45, 0xffbfd8ffu)) == 2 && bolt.systems() == 2, "13: Säule und Blitz");
    float top = 0;
    for (const scene::Particle& q : bolt.list()[0].particles) top = std::max(top, q.z);
    check(top > 150.0f, fmt("13: die Säule ragt hoch (%.0f)", top));
    // Farbe des Ereignisses, wo der Satz keine hat; ein Halbmesser in Welteinheiten wird zum Modellrahmen.
    scene::Particles zone(3);
    check(fx.apply(zone, event(12, Role::There, 100, 0xffff8030u)) == 1 && zone.list()[0].rgb == 0xFF8030u,
          "12: allgemeine Wirkung in der Farbe des Ereignisses");
    scene::Particles ring(3);
    fx.apply(ring, event(15, Role::There, 150, 0xfffff2a0u));
    float reach = 0;
    for (const scene::Particle& q : ring.list()[0].particles) reach = std::max(reach, std::fabs(q.x));
    check(reach > 40 && reach < 110,
          fmt("15: Halbmesser 150 Welteinheiten gibt etwa 80 Modelleinheiten (%.0f)", reach));
}

// Bilder: jede Wirkung auf Schwarz gemessen, dazu ein Blatt mit allen auf der Welt (SACRED_TEST_SHOTS).
SACRED_TEST_DATA(art_fx_draw) {
    const Vfs vfs(game_dir, "");
    WorldData world(vfs);
    game::SessionConfig cfg;
    game::GameSession s(vfs, cfg);
    s.load_all();
    const int w = 960, h = 540;
    SoftRenderer soft(w, h);
    scene::TexturePages pages(soft, world.textures, 512);
    TextureLookup lookup;
    lookup.add_archive(&world.textures);
    scene::WorldScene ws(soft, world, s.store(), pages, nullptr);
    ws.building_state = [&](uint32_t b) { return s.game().building_state(b); };
    const char* out = std::getenv("SACRED_TEST_SHOTS");
    s.game().place_hero(game::CellPos{3237, 2527, 0});
    game::View v;
    v.width = w;
    v.height = h;
    v.center_on_units(s.game().hero().x, s.game().hero().y);
    const double hx = s.game().hero().x, hy = s.game().hero().y;
    const double base = s.terrain().stand_height(hx, hy, 0);

    for (const char* name : {"PARTICLE_SPARK02", "PARTICLE_SPARK06", "PARTICLE_SPARK07", "PARTICLE_GLOW01",
                             "PARTICLE_GLOW03", "PARTICLE_SMOKE04", "PARTICLE_CLOUD01"}) {
        uint32_t index = 0;
        check(lookup.locate_index(name, &index), std::string("Bild in texture.pak: ") + name);
    }

    const auto shot = [&](scene::Particles& p, bool world_on) {
        Image img;
        ws.pump(v);
        pages.begin_frame();
        soft.begin_frame(0xff000000u);
        if (world_on) ws.render(v, 0, {});
        p.draw(soft, v, pages, lookup, true);
        p.draw(soft, v, pages, lookup, false);
        soft.end_frame(&img);
        return img;
    };

    // NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding): Testtabelle, die Spalten lesen sich wie die Zeilen
    struct Case {
        const char* name;
        int art;
        Role role;
        double radius;
        uint32_t color;
        double wait;
        char hue;
        size_t min_px;
        int min_h, min_w;
    };
    const Case cases[] = {
        {"treffer-seraphim-1071", 1071, Role::Hit, 0, 0xffffffffu, 0.15, 'b', 150, 0, 0},
        {"treffer-gladiator-1059", 1059, Role::Hit, 0, 0xffffffffu, 0.15, 'g', 400, 0, 0},
        {"treffer-waldelfe-1062", 1062, Role::Hit, 0, 0xffffffffu, 0.15, 'g', 100, 0, 0},
        {"treffer-vampirin-1074", 1074, Role::Hit, 0, 0xffffffffu, 0.15, 'r', 100, 0, 0},
        {"treffer-dunkelelfe-1066", 1066, Role::Hit, 0, 0xffffffffu, 0.15, 'y', 100, 0, 0},
        {"blitz-13", 13, Role::There, 45, 0xffbfd8ffu, 0.1, 'b', 300, 120, 0},
        {"himmelsleuchten-15", 15, Role::There, 150, 0xfff2a0ffu, 0.4, 'y', 300, 0, 100},
        {"glaubensstaerke-21", 21, Role::Self, 60, 0xffffd040u, 0.4, 'y', 150, 60, 0},
        {"lichtschild-22", 22, Role::Self, 60, 0xffa8c8ffu, 0.4, 'b', 150, 0, 0},
        {"heilkraft-7", 7, Role::Self, 60, 0xff60ff60u, 0.4, 'g', 150, 0, 0},
        {"irritation-18", 18, Role::There, 50, 0xffffffffu, 0.3, 'y', 150, 0, 0},
        {"bekehrung-19", 19, Role::There, 50, 0xffffd040u, 0.3, 'y', 100, 60, 0},
        {"bfg-1018", 1018, Role::Self, 60, 0xff6080ffu, 0.2, 'b', 150, 0, 0},
        {"schienen-1019", 1019, Role::Self, 60, 0xff6080ffu, 0.2, 'b', 300, 0, 0},
        {"sprung-1017", 1017, Role::There, 90, 0xffd0c090u, 0.2, 'y', 100, 0, 0},
        {"feuerball-5", 5, Role::There, 40, 0xffff7a1au, 0.15, 'o', 150, 0, 0},
        {"phasen-1", 1, Role::Self, 60, 0xffb0a0ffu, 0.4, 'b', 150, 40, 0},
        {"wasserform-4", 4, Role::Self, 60, 0xff60b0ffu, 0.4, 'b', 150, 0, 0},
        {"steinhaut-2", 2, Role::Self, 60, 0xffa8c8ffu, 0.4, 'y', 100, 0, 0},
    };
    scene::ArtEffects fx;
    constexpr int kCols = 4, kCellW = 240, kCellH = 220;
    const int rows = (int(sizeof(cases) / sizeof(cases[0])) + kCols - 1) / kCols;
    Image sheet(kCols * kCellW, rows * kCellH, 0xff000000u);
    const int cx = int(v.screen_x(game::units_to_px_x(hx, hy))), cy = int(v.screen_y(game::units_to_px_y(hx, hy)));
    int index = 0;
    for (const Case& c : cases) {
        game::ArtFx e = event(c.art, c.role, c.radius, c.color);
        e.x = hx;
        e.y = hy;
        e.height = base;
        scene::Particles p(7);
        check(fx.apply(p, e) >= 1, std::string(c.name) + ": ein System");
        p.update(c.wait);
        const Lit m = measure(shot(p, false));
        check(m.n >= c.min_px && hue_is(m, c.hue) && m.height() >= c.min_h && m.width() >= c.min_w,
              fmt("%s: %zu helle Pixel (ab %zu), Farbe %c, %d x %d (ab %d x %d), rgb %.0f %.0f %.0f", c.name, m.n,
                  c.min_px, c.hue, m.width(), m.height(), c.min_w, c.min_h, m.r / double(std::max<size_t>(1, m.n)),
                  m.g / double(std::max<size_t>(1, m.n)), m.b / double(std::max<size_t>(1, m.n))));
        const Image on_world = shot(p, true);
        const int gx = (index % kCols) * kCellW, gy = (index / kCols) * kCellH;
        for (int y = 0; y < kCellH; ++y)
            for (int x = 0; x < kCellW; ++x) {
                const int sx = cx - kCellW / 2 + x, sy = cy - kCellH + 50 + y;
                if (sx >= 0 && sy >= 0 && sx < w && sy < h) sheet.at(gx + x, gy + y) = on_world.at(sx, sy);
            }
        if (out) save_bmp(path_join(out, std::string("kunstwirkung-") + c.name + ".bmp"), on_world);
        ++index;
    }
    if (out) save_bmp(path_join(out, "kunstwirkungen-blatt.bmp"), sheet);
}

namespace {

bool has(const std::vector<game::ArtFx>& all, int art, Role role) {
    return std::any_of(all.begin(), all.end(), [&](const game::ArtFx& e) { return e.art == art && e.role == role; });
}

// Lässt die Sitzung seconds Sekunden laufen und zählt die Systeme, die die Ereignisse der Künste daraus machen.
int step(ArtFixture& f, scene::Particles& p, scene::ArtEffects& fx, double seconds) {
    int made = 0;
    for (long i = 0, n = std::lround(seconds / kDt); i < n; ++i) {
        f.run(kDt);
        made += fx.update(p, *f.s, kDt);
    }
    return made;
}

// 1070: der Schlag meldet einen Treffer der Kunst, bei der Kreatur.
void check_hit_event(ArtFixture& f) {
    const uint32_t gob = f.goblin(2);
    f.arts().take_fx();
    check(started(f.make(1070, gob)), "1070 beginnt");
    const std::vector<game::ArtFx> got = f.arts().take_fx();
    check(has(got, 1070, Role::Hit), "1070: der Schlag meldet einen Treffer der Kunst");
    const game::ArtFx* hit = nullptr;
    for (const game::ArtFx& e : got)
        if (e.role == Role::Hit) hit = &e;
    const game::Creature* t = f.creature(gob);
    check(hit && t && std::fabs(hit->x - t->x) < 200 && std::fabs(hit->y - t->y) < 200 && hit->floor == 0,
          "1070: der Treffer liegt bei der Kreatur");
    check(f.arts().take_fx().empty(), "die Ereignisse sind abgeholt");
}

// 13: Blitz am Ziel, keine Fläche. Gibt das Ziel zurück.
uint32_t check_lightning_event(ArtFixture& f) {
    f.home();
    f.clear();
    const uint32_t g3 = f.goblin(3);
    f.arts().take_fx();
    check(started(f.make(13, g3)), "13: Blitz");
    const std::vector<game::ArtFx> got = f.arts().take_fx();
    check(has(got, 13, Role::There), "13: Einschlag am Ziel");
    check(f.arts().visuals().empty() ||
              std::none_of(f.arts().visuals().begin(), f.arts().visuals().end(),
                           [](const game::ArtVisual& v) { return v.kind == game::ArtVisual::Kind::Ring; }),
          "13: keine Fläche");
    return g3;
}

// 15: Beginn der Fläche am Punkt, die Fläche trägt die Kunst, Wellen von Funken.
void check_area_event(ArtFixture& f, uint32_t target, scene::Particles& p, scene::ArtEffects& fx) {
    f.heal(target);
    check(started(f.make(15, target)), "15: Heiliges Licht");
    const std::vector<game::ArtFx> got = f.arts().take_fx();
    check(has(got, 15, Role::There), "15: Beginn der Fläche am Punkt");
    bool ring15 = false;
    for (const game::ArtVisual& v : f.arts().visuals())
        ring15 = ring15 || (v.kind == game::ArtVisual::Kind::Ring && v.art == 15);
    check(ring15, "15: die Fläche trägt die Kunst");
    p.clear();
    const int made = step(f, p, fx, 1.5);
    check(made >= 10 && p.systems() >= 10, fmt("15: die Fläche macht Wellen von Funken (%d)", made));
}

// 1019: Beginn bei der Heldin, die Geschosse ziehen Funken hinter sich her.
void check_rail_event(ArtFixture& f, scene::Particles& p, scene::ArtEffects& fx) {
    f.home();
    f.clear();
    f.arts().reset();
    check(started(f.make(1019, 0)), "1019: Schienenschuss auf sich");
    const std::vector<game::ArtFx> got = f.arts().take_fx();
    check(has(got, 1019, Role::Self), "1019: Beginn bei der Heldin");
    const uint32_t shot = f.goblin(5);
    f.combat().attack(shot);
    p.clear();
    step(f, p, fx, 1.2);
    size_t trail = 0;
    for (const scene::ParticleSystem& sys : p.list()) trail += sys.rgb == 0x60A0FFu ? 1 : 0;
    check(trail >= 3, fmt("1019: die Geschosse ziehen Funken hinter sich her (%zu Systeme)", trail));
}

}  // namespace

// Künste des Helden in der Sitzung: Ereignisse, Daueranzeigen und die Systeme, die daraus werden.
SACRED_TEST_DATA(art_fx_session) {
    ArtFixture f(game_dir, 1);
    f.arts().learn_all();
    scene::Particles p(5);
    scene::ArtEffects fx;
    check_hit_event(f);
    const uint32_t g3 = check_lightning_event(f);
    check_area_event(f, g3, p, fx);
    check_rail_event(f, p, fx);
}
