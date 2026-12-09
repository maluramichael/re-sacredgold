// Karten (engine/hud map_screens, world_map, overview_map; engine/game/explored_map; engine/world/map_data;
// docs/module-hud.md "Karten"): Aufdecken, Abbildungen und Bilder, Bedienung ohne Fenster, Spielstand der Engine und
// des Originals, Bilder mit dem Software-Rasterer. Mit SACRED_HUD_DUMP=<ordner> werden sie als PNG geschrieben.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "core/image_file.h"
#include "game/hero_character.h"
#include "game/original_load.h"
#include "game/save_io.h"
#include "game/savegame.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "gamedata/original_save.h"
#include "gfx/soft_renderer.h"
#include "hud/hud.h"
#include "hud/hud_images.h"
#include "hud/hud_text.h"
#include "hud/map_screens.h"
#include "hud/overview_map.h"
#include "interact/interaction.h"
#include "script/interpreter.h"
#include "ui/font.h"
#include "ui/ui.h"
#include "world/map_data.h"
#include "world/world.h"

using namespace sacred;
using sacred::test::check;

namespace {

size_t set_bits(const game::ExploredMap& m) {
    size_t n = 0;
    for (const auto& [key, s] : m.sectors())
        for (uint8_t b : s.bits)
            for (; b; b &= uint8_t(b - 1)) ++n;
    return n;
}

// Alle in a aufgedeckten Bits, die b fehlen.
size_t missing_bits(const game::ExploredMap& a, const game::ExploredMap& b) {
    size_t n = 0;
    for (const auto& [key, s] : a.sectors()) {
        const game::ExploredMap::Sector* o = b.sector(key % 100, key / 100);
        for (size_t i = 0; i < s.bits.size(); ++i)
            for (uint8_t v = uint8_t(s.bits[i] & ~(o ? o->bits[i] : 0)); v; v &= uint8_t(v - 1)) ++n;
    }
    return n;
}

void walk_around(game::GameSession& s) {
    const game::CellPos start = s.start_cell();
    for (const auto& d :
         {std::make_pair(24, 0), std::make_pair(48, 4), std::make_pair(72, 24), std::make_pair(70, 60),
          std::make_pair(40, 70), std::make_pair(-30, 20), std::make_pair(-60, 30), std::make_pair(0, 0)}) {
        s.game().place_hero(game::CellPos{start.x + d.first, start.y + d.second, start.floor});
        s.update(1.0 / 60.0);
        s.run_pending_sectors();
    }
}

}  // namespace

SACRED_TEST(hud_map_explored) {
    game::ExploredMap m;
    // Bit je 2 x 2 Zellen: Byte (dy / 2) * 4 + dx / 16, Bit (dx / 2) & 7 (0x622B10).
    m.set_explored(64 * 3 + 5, 64 * 2 + 7);
    const game::ExploredMap::Sector* s = m.sector(3, 2);
    check(s && s->bits[12] == 0x04, "Byte und Bit einer Zelle");
    check(m.explored(64 * 3 + 4, 64 * 2 + 6) && !m.explored(64 * 3 + 6, 64 * 2 + 7), "2 x 2 Zellen je Bit");
    // Maske des Tags 29 Zellen breit, der Nacht 15, im Verlies kleiner (0x8915CC, 0x891328, 0x891409).
    game::ExploredMap day, night, dungeon;
    day.stamp(1000, 1000, game::StampKind::Day);
    night.stamp(1000, 1000, game::StampKind::Night);
    dungeon.stamp(1000, 1000, game::StampKind::Dungeon);
    check(day.explored(1014, 1000) && day.explored(986, 1000) && !day.explored(1016, 1000), "Tag: 14 Zellen weit");
    check(night.explored(1007, 1000) && !night.explored(1010, 1000), "Nacht: 7 Zellen weit");
    check(set_bits(day) > set_bits(night) && set_bits(night) > set_bits(dungeon) && set_bits(dungeon) > 0,
          "Tag, Nacht, Verlies");
    check(missing_bits(night, day) == 0, "Nacht liegt im Tag");

    const uint32_t before = m.revision();
    m.visit(640, 640, game::StampKind::Day);
    check(m.revision() > before && m.entered(10, 10) && m.seen(11, 11) && !m.seen(12, 10), "betreten und gesehen");
    const uint32_t after = m.revision();
    m.visit(640, 640, game::StampKind::Day);
    check(m.revision() == after, "dieselbe Zelle stempelt nicht erneut");

    m.set_pin(12345.5, 678.25);
    game::SaveWriter w;
    m.save(w);
    game::SaveReader r(ByteView(w.data().data(), w.size()));
    const game::ExploredMap back = game::ExploredMap::load(r);
    r.expect_end();
    check(set_bits(back) == set_bits(m) && missing_bits(m, back) == 0 && back.entered(10, 10), "Bits zurück");
    check(back.has_pin() && back.pin_x() == 12345.5 && back.pin_y() == 678.25, "Nadel zurück");
}

SACRED_TEST_DATA(world_map_data) {
    Vfs vfs(game_dir, "");
    const TextureArchive tex(vfs.require("PAK/texture.pak"));
    for (int row = 0; row < mapdata::kWorldRows; ++row)
        for (int col = 0; col < mapdata::kWorldCols; ++col) {
            const int i = tex.find(mapdata::world_tile_name(row, col));
            check(i >= 0 && tex.info(uint32_t(i)).width == 256 && tex.info(uint32_t(i)).height == 256,
                  "Bild der Weltkarte " + mapdata::world_tile_name(row, col));
        }
    const SectorArchive sectors(vfs.require("World/sectors.keyx"), vfs.require("World/sectors.wldx"));
    size_t with = 0;
    for (uint32_t i = 0; i < sectors.count(); ++i)
        with += tex.find(mapdata::minimap_name(sectors.key(i).x, sectors.key(i).y)) >= 0 ? 1 : 0;
    std::printf("     %zu von %u Sektoren mit MINIMAP-Bild\n", with, sectors.count());
    check(with * 100 >= size_t(sectors.count()) * 99, "fast jeder Sektor hat sein Bild");
    size_t n = 0;
    const mapdata::CellPoint* portals = mapdata::portals(&n);
    for (size_t i = 0; i < n; ++i)
        check(sectors.find(portals[i].x >> 6, portals[i].y >> 6) != nullptr,
              "Teleporter " + std::to_string(i) + " liegt in einem Sektor");
    for (const char* name :
         {"MOUSE_PUSHPIN.TGA", "WORLDMAP_WAYPOINT.TGA", "MOUSE_TRADER.TGA", "MOUSE_BLACKSMITH.TGA", "MOUSE_COMBO.TGA"})
        check(tex.find(name) >= 0, name);
    // Abbildung (0x6CB3B0): der Start der Seraphim liegt in Ancaria, hin und zurück derselbe Punkt.
    const double ux = 3236.5 * mapdata::kUnits, uy = 2511.5 * mapdata::kUnits;
    double mx = 0, my = 0, bx = 0, by = 0;
    mapdata::world_map_pixel(ux, uy, mx, my);
    mapdata::world_map_units(mx, my, bx, by);
    check(std::abs(mx - (725 * 0.35741 + 1018.75)) < 0.5 && std::abs(my - (5748 * 0.35794 - 186.95)) < 0.5,
          "Kartenpixel in Zellen gerechnet");
    check(my > 3 * 256 && my < mapdata::kWorldHeight && mx > 0 && mx < mapdata::kWorldWidth, "Start in Ancaria");
    check(std::abs(bx - ux) < 0.01 && std::abs(by - uy) < 0.01, "zurück auf die Welteinheiten");
}

SACRED_TEST_DATA(hud_world_map_window) {
    Vfs vfs(game_dir, "");
    FontLibrary lib;
    lib.add(path_join(game_dir, "font/ANTQS__.TTF"));
    lib.add(path_join(game_dir, "font/CAROLING.TTF"));
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    game::GameSession s(vfs, cfg);
    interact::Interaction in(s);
    s.load_all();
    auto step = [&] {
        for (int i = 0; i < 12; ++i) {
            if (!in.paused()) s.update(1.0 / 60.0);
            in.update(1.0 / 60.0);
            s.run_pending_sectors();
        }
        for (int i = 0; i < 8 && in.window_open(); ++i) in.choose(0);
    };
    step();
    check(s.explored().explored(s.start_cell().x, s.start_cell().y), "der Start ist aufgedeckt");
    for (int quest : {2301, 2413}) {
        s.interpreter().set_up_quest(quest);
        s.interpreter().trigger_quest(quest);
        step();
    }
    walk_around(s);

    FontCache fonts;
    Ui ui(fonts);
    hud::Hud h;
    hud::MapScreens maps;
    UiScale us = make_ui_scale(1024, 768);
    const auto frame = [&](hud::HudInput input, hud::MapInput map, bool blocked = false) {
        ui.begin(nullptr, us, UiInput());
        const hud::MapFrame f = maps.before_hud(ui, input, map, h, s, blocked);
        h.frame(ui, input, s.character(), 720);
        return f;
    };
    const hud::HudInput none;
    const hud::MapInput idle;
    hud::HudInput i, esc;
    i.key_inventory = true;
    esc.key_escape = true;
    hud::MapInput m;
    m.key_m = true;
    const auto at = [&](float x, float y) {
        hud::HudInput p;
        p.mouse_x = x;
        p.mouse_y = y;
        return p;
    };
    const auto click = [&](const std::string& target) {
        hud::HudInput p;
        const bool found =
            hud::WorldMapWindow::target(target, us, p.mouse_x, p.mouse_y) ||
            hud::Hud::target(target, us, s.character().hero_class(), s.character().level(), p.mouse_x, p.mouse_y);
        check(found, "Ziel " + target);
        p.left_pressed = true;
        return frame(p, idle);
    };

    // Öffnen und Schließen.
    frame(i, idle);
    const hud::MapFrame opened = frame(none, m);
    check(maps.world_open() && opened.opened && !h.inventory_open(), "M öffnet und schließt das Inventar");
    float sx = 0, sy = 0;
    maps.world().screen_of(us, s.game().hero().x, s.game().hero().y, sx, sy);
    check(std::abs(sx - 512) <= 1.5f && std::abs(sy - 384) <= 1.5f, "der Held steht in der Mitte");
    frame(i, idle);
    check(!h.inventory_open(), "andere Tasten tun bei offener Karte nichts");
    const hud::MapFrame closed = frame(esc, idle);
    check(!maps.world_open() && closed.escape_used, "Esc schließt die Karte");
    click("map");
    check(maps.world_open(), "Knopf der Leiste öffnet");
    click("map:close");
    check(!maps.world_open(), "Knopf Schließen");
    frame(none, m, true);
    check(!maps.world_open(), "bei Dialog oder Händler öffnet M nicht");
    frame(none, m);
    frame(none, m);
    check(!maps.world_open(), "M schließt wieder");

    // Schieben am Rand und mit der rechten Taste.
    frame(none, m);
    double x0 = maps.world().scroll_x(), y0 = maps.world().scroll_y();
    hud::HudInput edge = at(0, 300);
    edge.dt = 0.5;
    frame(edge, idle);
    check(std::abs(maps.world().scroll_x() - (x0 - 120)) < 0.01 && maps.world().scroll_y() == y0, "Rand schiebt");
    hud::MapInput right;
    right.right_down = true;
    x0 = maps.world().scroll_x();
    frame(at(500, 300), right);
    frame(at(540, 320), right);
    check(std::abs(maps.world().scroll_x() - (x0 - 40)) < 0.01, "rechte Taste zieht die Karte");
    frame(none, idle);

    // Nadel setzen, wegnehmen, Modus beenden.
    click("map:pin");
    check(maps.world().pin_mode(), "Nadelmodus");
    hud::MapInput left;
    left.left_down = true;
    hud::HudInput press = at(700, 300);
    press.left_pressed = true;
    frame(press, left);
    frame(at(700, 300), idle);
    check(s.explored().has_pin(), "Loslassen setzt die Nadel");
    maps.world().screen_of(us, s.explored().pin_x(), s.explored().pin_y(), sx, sy);
    check(std::abs(sx - 700) < 0.5f && std::abs(sy - 300) < 0.5f, "Nadel am Zeiger");
    check(hud::collect_map_scene(s, &in, 720).markers[2].shown, "Kompassmarke 2");
    hud::HudInput rp = at(716, 316);
    rp.right_pressed = true;
    frame(rp, idle);
    check(!s.explored().has_pin() && maps.world().pin_mode(), "rechter Druck auf der Nadel nimmt sie weg");
    rp = at(300, 200);
    rp.right_pressed = true;
    frame(rp, idle);
    check(!maps.world().pin_mode(), "rechter Druck daneben beendet den Modus");

    // Lupe beim Halten der linken Taste.
    press = at(500, 400);
    press.left_pressed = true;
    frame(press, left);
    hud::HudInput held = at(500, 400);
    held.dt = 0.1;
    frame(held, left);
    check(std::abs(maps.world().lens() - 0.5f) < 0.01f, "Lupe blendet ein");
    held.dt = 0.2;
    frame(held, left);
    check(maps.world().lens() == 1.0f, "Lupe ganz");
    frame(held, idle);
    check(maps.world().lens() < 0.01f, "Lupe weg beim Loslassen");
    frame(esc, idle);

    // Übersichtskarte nur solange gehalten.
    hud::MapInput tab;
    tab.overview_held = true;
    frame(none, tab);
    check(maps.overview_shown(), "Tab zeigt die Übersichtskarte");
    frame(none, idle);
    check(!maps.overview_shown(), "Loslassen nimmt sie weg");
    check(hud::overview_alpha(127) == 128 && hud::overview_alpha(254) == 96 && hud::overview_alpha(0) == 255,
          "Durchsicht der Übersichtskarte");
    float ax = 0, ay = 0;
    int image = 0;
    check(hud::overview_arrow(100, 100, ax, ay, image) && image == 235 && std::abs(ax - 512) < 0.1f,
          "Ziel im Südosten der Welt: unten");
    check(hud::overview_arrow(100, -100, ax, ay, image) && image == 237 && std::abs(ay - 382) < 0.1f, "rechts");
    check(!hud::overview_arrow(0, 0, ax, ay, image), "ohne Richtung kein Pfeil");

    // Was die Karten zeigen.
    const hud::MapScene scene = hud::collect_map_scene(s, &in, 720);
    check(!scene.quests.empty() && !scene.difficulty.empty() && !scene.dots.empty(), "Quests, Schwierigkeit, Punkte");
    check(scene.markers[0].shown && scene.markers[1].shown, "Marken der Haupt- und der Nebenquest");
    for (const hud::MapQuest& q : scene.quests) {
        check(!q.title.empty(), "Titel des Questzeichens");
        std::printf("     Quest %d bei %d,%d: %s\n", q.id, q.cx, q.cy, q.title.c_str());
    }
    // SetMapIcon des Startskripts: Ortsnamen und Zeichen.
    std::printf("     %zu Ortsnamen, %zu Zeichen\n", scene.names.size(), scene.places.size());
    check(!scene.names.empty() && !scene.places.empty(), "Namen und Zeichen aus SetMapIcon");
    // Hilfetexte des Originals zu den Tasten: Tab zeigt die Übersichtskarte (9914).
    std::string help = hud::res_text(s.data(), 9914);
    std::transform(help.begin(), help.end(), help.begin(), [](char c) { return char(std::toupper(uint8_t(c))); });
    check(help.find("TAB") != std::string::npos, "Hilfetext 9914 nennt Tab");

    // Bilder: Welt als Hintergrund, Leiste mit Kompassnadeln, darüber die Karten.
    const TextureArchive tex(vfs.require("PAK/texture.pak"));
    const char* dump = std::getenv("SACRED_HUD_DUMP");
    WorldData world(vfs);
    WorldRenderer ground(world);
    for (const auto& res : {std::make_pair(1024, 768), std::make_pair(1920, 1080)}) {
        us = make_ui_scale(res.first, res.second);
        SoftRenderer r(res.first, res.second);
        hud::HudImages images;
        images.load(tex, r);
        check(images.missing() == 0, "alle Texturen der Oberfläche");
        h.set_images(&images);
        maps.reset();
        maps.set_assets(&images, &tex);
        Image back(res.first, res.second);
        const game::Hero& hero = s.game().hero();
        ground.render(back, game::units_to_px_x(hero.x, hero.y), game::units_to_px_y(hero.x, hero.y) - 60, 0,
                      res.second / 768.0);
        const TextureId bg = r.create_texture(back);
        s.explored().set_pin(hero.x + 3000, hero.y - 2500);
        const std::string size = res.first == 1024 ? "" : "-1080p";
        const auto shot = [&](const std::string& name) {
            r.begin_frame(0xff000000u);
            r.draw_texture(bg, 0, 0);
            ui.begin(&r, us, UiInput());
            r.set_filter(TextureFilter::Linear);
            maps.set_compass(h, s, &in);
            double gx = 0, gy = 0;
            if (in.compass_target(gx, gy)) h.set_compass(gx - hero.x, gy - hero.y);
            h.draw(ui, s.character(), 720);
            maps.draw_overview(ui, s, &in, 720, 127, true);
            maps.draw_world(ui, s, &in, 720);
            Image img;
            r.end_frame(&img);
            if (dump) write_file(std::string(dump) + "/" + name + size + ".png", encode_png(img));
            return img;
        };
        const Image plain = shot("leiste");
        frame(none, tab);
        const Image overview = shot("uebersichtskarte");
        const int cx = res.first / 2, cy = res.second / 2;
        size_t changed = 0;
        for (int y = cy - 100; y < cy + 100; ++y)
            for (int x = cx - 100; x < cx + 100; ++x) changed += plain.at(x, y) != overview.at(x, y) ? 1 : 0;
        check(changed > 10000, "Übersichtskarte in der Mitte: " + std::to_string(changed));
        check(overview.at(res.first - 5, res.second / 2) == plain.at(res.first - 5, res.second / 2),
              "außerhalb ihres Fensters bleibt die Welt");
        frame(none, m);
        const Image world_map = shot("weltkarte");
        check(world_map.at(cx / 2, cy) != plain.at(cx / 2, cy), "Weltkarte über dem Schirm");
        size_t white = 0;  // ein verlorenes Bild erschiene als weiße Fläche
        for (int y = 100; y < res.second - 100; ++y)
            for (int x = 100; x < res.first - 100; ++x) white += (world_map.at(x, y) & 0xffffff) == 0xffffff ? 1 : 0;
        check(white < 2000, "Bilder der Weltkarte geladen: " + std::to_string(white));
        // Hinweis über dem Questzeichen.
        const hud::MapQuest& q = scene.quests.front();
        float qx = 0, qy = 0;
        maps.world().screen_of(us, game::cell_center_units(q.cx), game::cell_center_units(q.cy), qx, qy);
        frame(at(qx, qy), idle);
        shot("weltkarte-quest");
        press = at(float(cx), float(cy) + 10);
        press.left_pressed = true;
        frame(press, left);
        held = at(float(cx), float(cy) + 10);
        held.dt = 0.3;
        frame(held, left);
        shot("weltkarte-lupe");
        frame(held, idle);
        float px = 0, py = 0;
        hud::WorldMapWindow::target("map:close", us, px, py);
        frame(at(px, py), idle);
        shot("weltkarte-knopf");
        frame(esc, idle);
        // Reise-Karte der Teleportersteine (#3748): zwei freigeschaltete Steine mit Namen, die übrigen blass.
        {
            std::vector<hud::MapStone> stones;
            for (const interact::Portal* p : interact::portal_list(false))
                stones.push_back(hud::MapStone{p->id, p->cx, p->cy, p->id <= 1, in.display_text(p->label)});
            const interact::Portal* home = interact::portal(0);
            maps.world().open_travel(us, game::cell_center_units(home->cx), game::cell_center_units(home->cy), stones,
                                     in.display_text("UI_PORTAL_TITLE"));
            frame(none, idle);
            const Image travel = shot("weltkarte-steine");
            check(travel.at(cx, cy) != world_map.at(cx, cy), "Reise-Karte: der Stein in der Mitte ist gezeichnet");
            frame(esc, idle);
            check(!maps.world_open(), "Esc schließt die Reise-Karte");
        }
        r.destroy_texture(bg);
        maps.release(r);
        images.release(r);
        h.set_images(nullptr);
    }
    s.explored().clear_pin();
}

SACRED_TEST_DATA(savegame_map) {
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    game::GameSession s(vfs, cfg);
    s.load_all();
    const size_t at_start = set_bits(s.explored());
    walk_around(s);
    check(set_bits(s.explored()) > at_start * 2, "Laufen deckt auf");
    s.explored().set_pin(170000, 130000);
    const std::vector<uint8_t> save = game::save_session(s);

    game::GameSession back(vfs, cfg);
    back.load_all();
    check(missing_bits(s.explored(), back.explored()) > 0, "die frische Sitzung weiß weniger");
    std::string error;
    check(game::load_session_state(back, ByteView(save.data(), save.size()), &error), "Laden: " + error);
    check(set_bits(back.explored()) == set_bits(s.explored()) && missing_bits(s.explored(), back.explored()) == 0,
          "Aufgedecktes wie gespeichert");
    check(back.explored().has_pin() && back.explored().pin_x() == 170000, "Nadel wie gespeichert");
}

SACRED_TEST_DATA(savegame_map_original) {
    const char* env = std::getenv("SACRED_ORACLE");
    const std::string dir = path_join(env && *env ? std::string(env) : path_join(game_dir, "../oracle"), "saves");
    Vfs vfs(game_dir, "");
    int seen = 0;
    for (const char* file : {"GAME01.PAK", "GAME00-gelaufen.PAK"}) {
        const std::string path = path_join(dir, file);
        if (!file_exists(path)) {
            std::printf("     übersprungen, Spielstand fehlt: %s\n", path.c_str());
            continue;
        }
        ++seen;
        const std::vector<uint8_t> raw = read_file(path);
        const OriginalSave save = read_original_save(ByteView(raw.data(), raw.size()));
        game::SessionConfig cfg;
        cfg.hero.hero_class = save.info.hero_class;
        cfg.hero.name = save.info.summary.name;
        game::GameSession s(vfs, cfg);
        s.load_all();
        std::vector<std::string> notes;
        std::string error;
        check(game::apply_original_save(s, save, notes, &error), "Anwenden: " + error);
        const int cx = game::unit_to_cell(save.hero.x), cy = game::unit_to_cell(save.hero.y);
        check(s.explored().entered(cx >> 6, cy >> 6), "der Sektor des Helden ist betreten");
        // Die Maske des Tags um den Helden liegt ganz im Aufgedeckten des Originals.
        game::ExploredMap stamp;
        stamp.stamp(cx, cy, game::StampKind::Day);
        std::printf("     %s: %zu Bits aufgedeckt, Stempel am Helden %zu, davon fehlen %zu\n", file,
                    set_bits(s.explored()), set_bits(stamp), missing_bits(stamp, s.explored()));
        check(missing_bits(stamp, s.explored()) == 0, std::string(file) + ": Stempel im Stand des Originals");
        // GAME01 wurde am Start gespeichert, ohne dass die Heldin gelaufen ist: genau der eine Stempel.
        if (std::string(file) == "GAME01.PAK")
            check(set_bits(s.explored()) == set_bits(stamp), "genau die Maske der Exe, kein Bit mehr");
    }
    std::printf("     %d Spielstände des Originals\n", seen);
}
