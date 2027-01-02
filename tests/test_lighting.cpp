// Lichtquellen, Nacht und Verliesdunkel (engine/scene/lighting.h, #3713).
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "core/image.h"
#include "game/clock.h"
#include "game/game.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "gfx/soft_renderer.h"
#include "scene/lighting.h"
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

}  // namespace

SACRED_TEST(game_lights) {
    using scene::light_colour;
    using scene::light_level;
    check(light_colour(32, 255, false) == 0xff68686au && light_colour(32, 255, false) == game::world_light(23 * 60),
          "Nacht fern jeder Quelle (104, 104, 106) wie game::world_light");
    check(light_colour(255, 255, false) == 0xff9f9fb5u, "Nacht im vollen Licht (159, 159, 181)");
    check(light_colour(32, 0, false) == 0xffffffffu, "am Tag weiß");
    check(light_colour(32, 255, true) == 0xff585858u && light_colour(255, 0, true) == 0xffffffffu &&
              light_colour(100, 0, true) == light_colour(100, 255, true),
          "Verlies: graue Rampe 88 bis 255, unabhängig von der Uhr");
    const std::vector<scene::LightSource> one{{1000, 1000, 200}};
    check(light_level(one, 1000, 1000) == 232 && light_level(one, 1100, 1000) == 132 &&
              light_level(one, 1000, 1200) == 32 && light_level({}, 0, 0) == 32,
          "Stufe: 32 plus Radius minus Abstand");
    const std::vector<scene::LightSource> two{{0, 0, 600}, {50, 0, 200}};
    check(light_level(two, 0, 0) == 255 && light_level({{0, 0, 600}}, 0, 0) == 255, "Summe höchstens 255");
    using scene::hero_light_radius;
    check(hero_light_radius(1, false, 0, true) == 200 && hero_light_radius(1, true, 0, true) == 300,
          "Verlies 200, 300");
    check(hero_light_radius(1, false, 255, false) == 300 && hero_light_radius(5, false, 255, false) == 600 &&
              hero_light_radius(1, true, 255, false) == 450 && hero_light_radius(1, false, 0, false) == 700,
          "draußen: Nacht 300, Waldelfe doppelt, Fackel halb mehr, Tag 700");
}

SACRED_TEST_DATA(game_dungeon_light) {
    const Vfs vfs(game_dir, "");
    WorldData world(vfs);
    int found = 0;
    for (uint32_t i = 0; i < world.items.count(); ++i) {
        const StaticItemType& t = world.items.type(i);
        const int want = t.name == "SimpleLightTiny"     ? 220
                         : t.name == "SimpleLightSmall"  ? 300
                         : t.name == "SimpleLightMedium" ? 450
                         : t.name == "SimpleLightBig"    ? 600
                                                         : 0;
        if (want && (t.flags & kTypeLight) && t.light_radius == want) ++found;
    }
    check(found == 4, fmt("Items.pak: die vier SimpleLight-Typen mit Radius 220, 300, 450, 600 (%d)", found));

    game::SessionConfig cfg;
    game::GameSession s(vfs, cfg);
    s.load_all();
    const int w = 960, h = 540;
    SoftRenderer soft(w, h);
    scene::TexturePages pages(soft, world.textures, 512);
    scene::WorldScene ws(soft, world, s.store(), pages, nullptr);
    ws.building_state = [&](uint32_t b) { return s.game().building_state(b); };
    const auto shot = [&](int cx, int cy, int minute, bool lit, const char* name) {
        s.game().place_hero(game::CellPos{cx, cy, 0});
        game::View v;
        v.width = w;
        v.height = h;
        v.center_on_units(s.game().hero().x, s.game().hero().y);
        Image img;
        ws.pump(v);
        soft.begin_frame(0xff000000u);
        ws.render(v, 0, {});
        if (lit) scene::draw_world_light(soft, v, s, ws.lights(), minute);
        soft.end_frame(&img);
        if (const char* out = std::getenv("SACRED_TEST_SHOTS"))
            if (name) save_bmp(path_join(out, name), img);
        return img;
    };
    // Helligkeit eines Ausschnitts: Summe der drei Kanäle.
    const auto sum = [](const Image& img, int x0, int y0, int bw, int bh) {
        double n = 0;
        for (int y = y0; y < y0 + bh; ++y)
            for (int x = x0; x < x0 + bw; ++x) {
                const uint32_t p = img.pixels[size_t(y) * img.width + x];
                n += (p >> 16 & 255) + (p >> 8 & 255) + (p & 255);
            }
        return n;
    };

    // Verlies nahe -tp 4824,389, mittags; der Held im Gang rechts der Stufen.
    const Image plain = shot(4826, 385, 12 * 60, false, "verlies-ohne-licht.bmp");
    const Image dark = shot(4826, 385, 12 * 60, true, "verlies.bmp");
    const game::SectorData* sector = s.store().peek(4826 / kSectorCells, 385 / kSectorCells);
    check(sector && sector->ls.sector.dungeon, "Sektor von 4826,385 ist ein Verlies");
    const double all = sum(dark, 0, 0, w, h) / sum(plain, 0, 0, w, h);
    const double nearby = sum(dark, w / 2 - 40, h / 2 - 40, 80, 80) / sum(plain, w / 2 - 40, h / 2 - 40, 80, 80);
    check(all < 0.9 && nearby > all + 0.05,
          fmt("Verlies dunkel (%.2f des Bilds ohne Licht), beim Helden %.2f, %zu Lampen", all, nearby,
              ws.lights().size()));

    // Am Tag draußen ändert das Licht nichts.
    const Image day = shot(3237, 2527, 12 * 60, false, nullptr);
    check(shot(3237, 2527, 12 * 60, true, nullptr).pixels == day.pixels, "Tag draußen unverändert");
    // Nacht: beim Helden heller als in der Ecke.
    const Image night = shot(3237, 2527, 23 * 60 + 30, true, "nacht-kapelle.bmp");
    const double night_near = sum(night, w / 2 - 40, h / 2 - 40, 80, 80) / sum(day, w / 2 - 40, h / 2 - 40, 80, 80);
    const double night_corner = sum(night, 0, 0, 160, 120) / sum(day, 0, 0, 160, 120);
    check(night_near > night_corner + 0.05 && night_corner < 0.7,
          fmt("Nacht: beim Helden %.2f, in der Ecke %.2f, %zu Lampen", night_near, night_corner, ws.lights().size()));
    auto& inv = s.character().inventory();
    game::InventoryItem sword;
    check(inv.remove(inv.equipped(rules::kRightHand), &sword), "Take the starting sword");
    sword.values.bonus_effect[0] = 865;
    sword.values.bonus_value[0] = 50;
    check(inv.add_equipped(sword, rules::kRightHand) != 0, "Equip a light bonus");
    s.character().refresh();
    constexpr bool kLit = true;
    const Image brighter = shot(3237, 2527, 23 * 60 + 30, kLit, "chapel-light-865.bmp");
    check(sum(brighter, 0, 0, w, h) > sum(night, 0, 0, w, h), "865 extends the light at night");
}
