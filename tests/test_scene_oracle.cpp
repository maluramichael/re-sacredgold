// S6 (docs/plan.md): die erste Spielszene (Seraphim in der Kapelle) in 1024 x 768 gegen das Orakel, mit dem
// Software-Renderer und denselben Bausteinen wie das Spiel (Welt, Figuren, Leiste, Bildnis, Kamera des
// Original-Modus). Orakelbild: Lauf s6-gog, also das Original mit der Settings.cfg der GOG-Installation (32 Bit,
// DETAILLEVEL 2):
//   pwsh -File tools/oracle.ps1 -Scenario tools/oracle/scenarios/s6.txt -Name s6-gog -Settings
//        .local/game/__support/app/Settings.cfg
// Orakel-Ordner aus SACRED_ORACLE, sonst <spiel>/../oracle. Ohne das Bild wird der Fall übersprungen.
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "core/image_file.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "gfx/soft_renderer.h"
#include "hud/hud.h"
#include "hud/hud_images.h"
#include "hud/item_pictures.h"
#include "interact/interaction.h"
#include "model/mdl.h"
#include "model/render.h"
#include "oracle_path.h"
#include "scene/actor_scene.h"
#include "scene/streamer.h"
#include "scene/world_scene.h"
#include "ui/font.h"
#include "ui/frontend_assets.h"
#include "ui/ui.h"
#include "world/world.h"

using namespace sacred;
using sacred::test::check;

SACRED_TEST_DATA(scene_chapel_vs_oracle) {
    const std::string oracle = test::oracle_path(game_dir, "s6-gog/p09-kapelle.png");
    if (!file_exists(oracle)) {
        std::printf("     übersprungen, Orakelbild fehlt: %s\n", oracle.c_str());
        return;
    }
    const Image want = load_image_file(oracle);

    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;  // Seraphim, Ancaria, wie ein neues Spiel
    cfg.exe_path_search = true;
    game::GameSession s(vfs, cfg);
    interact::Interaction in(s);
    s.load_all();
    // Die drei Fenster am Start schließen wie im Orakel (erster Knopf), dazwischen läuft das Spiel weiter.
    for (int i = 0; i < 240; ++i) {
        if (in.window_open() && i % 30 == 29) in.choose(0);
        if (!in.paused()) s.update(1.0 / 60.0);
        in.update(1.0 / 60.0);
    }
    check(!in.window_open(), "Startfenster geschlossen");
    double tx = 0, ty = 0;
    check(in.compass_target(tx, ty), "die erste Hauptquest hat ein Kompassziel");
    // Die Novizin (Typ 679) läuft per NPC_Goto durch die Kapellentür auf Zelle 3237, 2514 und steht im nativen Lauf
    // des Originals dort (Karte 3494, Hook-Befehl "find 679").
    for (int i = 0; i < 360; ++i) s.update(1.0 / 60.0);
    bool novice = false;
    for (const game::Creature& c : s.population().creatures())
        novice = novice || (c.type == 679 && c.floor == 1 && !c.moving() && c.cell_x() == 3237 && c.cell_y() == 2514);
    check(novice, "Novizin steht wie im Original auf Zelle 3237, 2514");

    WorldData world(vfs);
    SoftRenderer soft(1024, 768);
    scene::TexturePages pages(soft, world.textures, 1024);
    TextureArchive extra(vfs.require("PAK/texture03.pak"));
    pages.add_archive(extra);
    TextureLookup lookup;
    lookup.add_archive(&world.textures);
    lookup.add_archive(&extra);
    ModelPak models(vfs.require("PAK/models.pak"));
    scene::ActorModels cache(models);
    cache.set_load_per_frame(1000);
    scene::ActorScene actors(s, cache, lookup, pages);
    scene::WorldScene scene(soft, world, s.store(), pages);
    scene.building_state = [&s](uint32_t b) { return s.game().building_state(b); };

    TextureArchive tex(vfs.require("PAK/texture.pak"));
    FrontendAssets assets(vfs, soft, tex);
    FontCache fonts;
    Ui ui(fonts);
    ui.set_images(&assets.images());
    hud::HudImages hud_images;
    hud_images.load(tex, soft);
    hud::ItemPictures pictures(models, lookup, s.data());
    hud::Hud hud;
    hud.set_images(&hud_images);
    hud.set_pictures(&pictures);

    const game::Hero& h = s.game().hero();
    game::OriginalCamera camera;
    camera.follow(h.x, h.y, s.game().hero_height());
    // Lage und Kamera, wie sie im Speicher des Originals stehen (docs/module-world.md "Kamera").
    check(int(h.x) == 173688 && int(h.y) == 134781, "Held in ganzen Welteinheiten wie im Original (173688, 134781)");
    check(camera.x == 34799 && camera.y == 137951,
          "Kamera " + std::to_string(camera.x) + ", " + std::to_string(camera.y) + " (im Original 34799, 137951)");
    game::View v;
    v.width = 1024;
    v.height = 768;
    v.zoom = 1;
    v.cam_x = camera.x;
    v.cam_y = camera.y;

    Image got;
    for (int frame = 0; frame < 2; ++frame) {
        std::vector<scene::SceneObject> objects;
        cache.begin_frame(1.0);
        actors.collect(v, 1.0, objects);
        scene.pump(v);
        soft.begin_frame(0xff000000u);
        scene.render(v, 0.0, objects);
        ui.begin(&soft, UiScale(), UiInput());
        soft.set_filter(TextureFilter::Linear);
        double gx = 0, gy = 0;
        if (in.compass_target(gx, gy)) hud.set_compass(gx - h.x, gy - h.y);
        hud.draw(ui, s.character(), 480.0);
        soft.end_frame(&got);
    }
    test::dump_shots("chapel", got, want);
    check(got.width == want.width && got.height == want.height, "beide 1024 x 768");
    if (got.width != want.width || got.height != want.height) return;

    // Anteil der Pixel, die in einem Kanal um mehr als 24 abweichen, je Bereich in Promille. Die Bereiche lassen die
    // Truhe (Deckel) aus. Die Schwellen liegen knapp über dem
    // Gemessenen.
    struct Area {
        const char* name;
        int x0, y0, x1, y1;
        int limit;      // Promille
        int step = 24;  // ab diesem Unterschied in einem Kanal zählt ein Pixel
    };
    const Area areas[] = {
        {"Regale links", 0, 0, 280, 200, 10},
        {"Rückwand", 300, 40, 700, 140, 20},
        // Links davon schwebt das Zeichen "?!" der Novizin: seine Phase ist von Lauf zu Lauf eine andere.
        {"Boden vor der Rückwand", 440, 270, 470, 360, 5},
        {"Bänke unten", 360, 470, 640, 640, 15},
        {"Pflaster rechts", 975, 150, 1024, 640, 30},
        {"Held mit Schattenpunkten", 475, 245, 550, 400, 120},
        {"Bildnis", 930, 20, 1015, 135, 80},
        {"Trankgürtel", 468, 652, 560, 678, 30},
        {"Knopf Inventar", 400, 708, 428, 734, 80},
        {"Kunstplatz", 645, 695, 695, 745, 30},
        {"Waffenplatz", 330, 690, 392, 756, 90},
        {"Kompassnadel", 494, 686, 530, 734, 150, 64},
        {"Novizin", 255, 478, 292, 580, 320},  // Haltung wie das Original, Phase des Stehens offen
    };
    for (const Area& a : areas) {
        int bad = 0, total = 0;
        for (int y = a.y0; y < a.y1; ++y)
            for (int x = a.x0; x < a.x1; ++x) {
                const uint32_t p = got.at(x, y), q = want.at(x, y);
                int d = 0;
                for (int k = 0; k < 24; k += 8)
                    d = (std::max)(d, std::abs(int((p >> k) & 0xff) - int((q >> k) & 0xff)));
                ++total;
                bad += d > a.step ? 1 : 0;
            }
        const int permille = bad * 1000 / total;
        check(permille <= a.limit, std::string(a.name) + ": " + std::to_string(permille) +
                                       " von 1000 Pixeln weichen ab (höchstens " + std::to_string(a.limit) + ")");
    }
    int bad = 0;
    for (size_t i = 0; i < got.pixels.size(); ++i) {
        const uint32_t p = got.pixels[i], q = want.pixels[i];
        int d = 0;
        for (int k = 0; k < 24; k += 8) d = (std::max)(d, std::abs(int((p >> k) & 0xff) - int((q >> k) & 0xff)));
        bad += d > 24 ? 1 : 0;
    }
    const int permille = int(bad * 1000ll / (1024 * 768));
    check(permille <= 45, "ganzes Bild: " + std::to_string(permille) + " von 1000 Pixeln weichen ab (höchstens 45)");
    if (const char* out = std::getenv("SACRED_TEST_SHOT")) save_bmp(out, got);
}

// The autopilot has to play the same game on a busy machine: which sectors are loaded must not depend on the thread.
SACRED_TEST_DATA(scene_sectors_without_the_thread) {
    const Vfs vfs(game_dir, "");
    const WorldData world(vfs);
    SoftRenderer soft(1024, 768);
    scene::TexturePages pages(soft, world.textures, 64);
    scene::Streamer streamer(vfs);
    game::View v;
    v.width = 1024;
    v.height = 768;
    v.zoom = 1;
    v.cam_x = 34799;  // the chapel, as above
    v.cam_y = 137951;
    game::SectorStore threaded(vfs), direct(vfs);
    scene::WorldScene waits(soft, world, threaded, pages, &streamer);
    waits.pump(v);
    check(waits.stats().requested_sectors > 0 && threaded.size() == 0, "the game asks the thread and goes on");
    scene::WorldScene scene(soft, world, direct, pages, &streamer);
    scene.load_sectors_at_once();
    scene.pump(v);
    check(scene.stats().requested_sectors == 0 && int(direct.size()) == waits.stats().requested_sectors,
          "the autopilot has all " + std::to_string(direct.size()) + " sectors of the view after one frame");
}
