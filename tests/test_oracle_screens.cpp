// Ganze Bilder und Zustände gegen das Orakel (docs/plan.md, Schritte S3 bis S8 und S10): Hauptmenü und Feldzüge, die
// Heldenwahl je Klasse, das Ladebild des neuen Spiels, der Zustand am Start, Bilder nach dem Laden und unterwegs, das
// Inventar mit Werte-Fenster. Die Orakelbilder liegen unter <spiel>/../oracle (oder SACRED_ORACLE), nie im Repo; ohne
// sie werden die Fälle übersprungen. SACRED_TEST_SHOTS=<ordner> legt das Bild der Engine und ein Differenzbild je Fall
// ab.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "core/image.h"
#include "core/image_file.h"
#include "game/camera.h"
#include "game/coords.h"
#include "game/game.h"
#include "game/hero_character.h"
#include "game/original_load.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "gamedata/hero_save.h"
#include "gamedata/original_save.h"
#include "gfx/soft_renderer.h"
#include "hud/hud.h"
#include "hud/hud_images.h"
#include "hud/hud_text.h"
#include "hud/item_pictures.h"
#include "interact/interaction.h"
#include "model/mdl.h"
#include "model/render.h"
#include "oracle_path.h"
#include "rules/character.h"
#include "scene/actor_scene.h"
#include "scene/world_scene.h"
#include "ui/font.h"
#include "ui/frontend.h"
#include "ui/frontend_assets.h"
#include "ui/settings.h"
#include "ui/ui.h"
#include "video/movie_player.h"
#include "video/movie_screen.h"
#include "world/world.h"

using namespace sacred;
using sacred::test::channel_gap;
using sacred::test::check;
using sacred::test::dump_shots;
using sacred::test::native_oracle_path;
using sacred::test::oracle_path;

namespace {

struct Rect {
    int x0, y0, x1, y1;
};

bool inside(const std::vector<Rect>& rects, int x, int y) {
    for (const Rect& r : rects)
        if (x >= r.x0 && x < r.x1 && y >= r.y0 && y < r.y1) return true;
    return false;
}

// Pixel in Promille eines Bereichs, die in einem Kanal um mehr als 24 abweichen, ohne die Rechtecke in mask.
int permille_off(const Image& got, const Image& want, const Rect& r, const std::vector<Rect>& mask = {}) {
    int bad = 0, total = 0;
    for (int y = r.y0; y < r.y1; ++y)
        for (int x = r.x0; x < r.x1; ++x) {
            if (inside(mask, x, y)) continue;
            ++total;
            bad += channel_gap(got.at(x, y), want.at(x, y)) > 24 ? 1 : 0;
        }
    return total ? bad * 1000 / total : 0;
}

FontLibrary& fonts_registered(const std::string& game_dir) {
    static FontLibrary lib;
    static bool done = false;
    if (!done) {
        done = true;
        lib.add(path_join(game_dir, "font/ANTQS__.TTF"));
        lib.add(path_join(game_dir, "font/CAROLING.TTF"));
    }
    return lib;
}

const GameData& game_data(const std::string& game_dir) {
    static std::unique_ptr<GameData> g;
    if (!g) {
        Vfs vfs(game_dir, "");
        g = std::make_unique<GameData>(GameData::load(vfs));
    }
    return *g;
}

}  // namespace

// S4: Heldenwahl des Feldzugs Ancaria (Orakel `heroes`, tools/oracle/scenarios/heroes.txt): jede der acht Klassen
// angeklickt (h02 bis h09), die Schwierigkeitsliste offen (h10), Silber (h11), die Vorgabe gelöscht und 75 Zeichen
// getippt (h13), Sonderzeichen (h14). Original-Modus, 1024 x 768, Software-Renderer, Zeiger unten rechts. Ausgenommen
// sind der Mauszeiger des Orakels und die Versionszeile "2.28 ASE" (die Engine schreibt ihre eigene).
SACRED_TEST_DATA(ui_hero_choice_vs_oracle) {
    struct Case {
        const char* file;
        int limit;  // Promille abweichender Pixel im ganzen Bild
    };
    // Die Figuren stehen in jedem Lauf in einer anderen Phase ihrer Ruhebewegung, das Wasser dahinter bewegt sich
    // auch: zwei native Aufnahmen derselben Wahl weichen 12 bis 24 Promille voneinander ab (docs/slice.md,
    // "Reproducibility"), die Grenze liegt deshalb über dem Gemessenen (55 bis 66) und nicht darunter.
    constexpr int kMoving = 70;
    static const Case kClasses[8] = {{"heroes/h02-gladiator.png", kMoving}, {"heroes/h03-seraphim.png", kMoving},
                                     {"heroes/h04-daemon.png", kMoving},    {"heroes/h05-zwerg.png", kMoving},
                                     {"heroes/h06-waldelfe.png", kMoving},  {"heroes/h07-kampfmagier.png", kMoving},
                                     {"heroes/h08-dunkelelf.png", kMoving}, {"heroes/h09-vampirin.png", kMoving}};
    fonts_registered(game_dir);
    const GameData& gd = game_data(game_dir);
    Vfs vfs(game_dir, "");
    TextureArchive tex(path_join(game_dir, "PAK/texture.pak"));
    SoftRenderer soft(1024, 768);
    TextureArchive tex03(vfs.require("PAK/texture03.pak"));
    ModelPak models(vfs.require("PAK/models.pak"));
    TextureLookup lookup;
    lookup.add_archive(&tex);
    lookup.add_archive(&tex03);
    FrontendAssets assets(vfs, soft, tex);
    assets.enable_figures(&models, &lookup, &gd.items);
    FontCache cache;
    FrontendData data;
    data.texts = &gd.texts;
    data.heroes = &gd.heroes;
    data.weapons = &gd.weapons;
    data.items = &gd.items;
    Frontend fe(Look::Underworld, cache, data);
    fe.set_original_mode(true);
    fe.set_assets(&assets);
    fe.open_hero(true, true);

    Image got;
    auto frames = [&](float mx, float my, bool down, bool pressed, bool released, const std::string& typed = "",
                      bool backspace = false) {
        UiInput in;
        in.dt = 0.02;
        in.mouse_x = mx;
        in.mouse_y = my;
        in.mouse_down = down;
        in.mouse_pressed = pressed;
        in.mouse_released = released;
        in.typed = typed;
        in.key_backspace = backspace;
        soft.begin_frame(0xff000000u);
        fe.frame(&soft, 1024, 768, in);
        soft.end_frame(&got);
    };
    auto click = [&](float x, float y) {
        frames(x, y, false, false, false);
        frames(x, y, true, true, false);
        frames(x, y, false, false, true);
        frames(1000, 600, false, false, false);
    };
    auto settle = [&] {
        for (int i = 0; i < 3; ++i) frames(1000, 600, false, false, false);
    };
    const std::vector<Rect> mask = {{990, 590, 1024, 630}, {955, 745, 1024, 768}};
    int seen = 0;
    auto compare = [&](const std::string& file, const std::string& name, int limit) {
        const std::string path = oracle_path(game_dir, file);
        if (!file_exists(path)) {
            std::printf("     übersprungen, Orakelbild fehlt: %s\n", path.c_str());
            return;
        }
        ++seen;
        const Image want = load_image_file(path);
        dump_shots(name, got, want);
        check(got.width == want.width && got.height == want.height, name + ": beide 1024 x 768");
        const int whole = permille_off(got, want, Rect{0, 0, 1024, 768}, mask);
        const int tablet = permille_off(got, want, Rect{283, 538, 742, 750}, mask);
        std::printf("     %s: ganz %d, Tafel %d Promille\n", file.c_str(), whole, tablet);
        check(whole <= limit, name + ": " + std::to_string(whole) + " von 1000 Pixeln weichen ab (höchstens " +
                                  std::to_string(limit) + ")");
    };

    for (int i = 0; i < 8; ++i) {
        fe.choose_hero(i);
        settle();
        compare(kClasses[i].file, "hero-" + std::to_string(i), kClasses[i].limit);
    }
    // Der Vampirin gewählt: Schwierigkeit aufklappen, Silber wählen.
    click(511, 622);
    settle();
    compare("heroes/h10-schwierigkeit-offen.png", "hero-diff-open", kMoving);
    click(511, 668);
    settle();
    compare("heroes/h11-silber.png", "hero-silver", kMoving);
    check(fe.difficulty() == 1, "Schwierigkeit Silber");
    // Wieder die Seraphim (Schwierigkeit zurück auf Bronze, Name auf die Vorgabe), Vorgabe löschen, 75 Zeichen tippen.
    click(215, 380);
    settle();
    check(fe.difficulty() == 0 && fe.hero_name() == "Seraphim", "andere Figur: Bronze und Vorgabename");
    for (int i = 0; i < 8; ++i) frames(1000, 600, false, false, false, "", true);
    frames(1000, 600, false, false, false,
           "01.02.03.04.05.06.07.08.09.10.11.12.13.14.15.16.17.18.19.20.21.22.23.24.25.");
    settle();
    check(fe.hero_name().size() == 63, "63 von 75 Zeichen im Namen");
    compare("heroes/h13-name-lang.png", "hero-name-long", kMoving);
    // Anderer Held setzt den Namen zurück; dann Sonderzeichen.
    click(100, 500);
    click(215, 380);
    settle();
    for (int i = 0; i < 8; ++i) frames(1000, 600, false, false, false, "", true);
    frames(1000, 600, false, false, false, "aZ09_-.,;:!?'\"/\\<>|*#");
    settle();
    compare("heroes/h14-name-sonderzeichen.png", "hero-name-special", kMoving);
    std::printf("     %d Orakelbilder der Heldenwahl verglichen\n", seen);
}

// S6: Zustand am Start. Das Original hat am Start der Kapelle gespeichert (GAME01.PAK,
// tools/oracle/scenarios/saves.txt, Seraphim, Ancaria, Bronze, nichts angefasst): die frische Sitzung der Engine muss
// dieselbe Lage, Richtung, Werte, Ausrüstung, denselben Rucksack und dieselben Fertigkeiten und Künste haben.
// Verglichen wird mit dem, was der Stand roh enthält (Attribute mit Items, Ausrüstung je Platz, Zellen des Rucksacks),
// nicht nur mit dem, was die Engine daraus baut.
SACRED_TEST_DATA(scene_start_state_vs_oracle) {
    const std::string path = oracle_path(game_dir, "saves/GAME01.PAK");
    if (!file_exists(path)) {
        std::printf("     übersprungen, Spielstand des Originals fehlt: %s\n", path.c_str());
        return;
    }
    const std::vector<uint8_t> bytes = read_file(path);
    const OriginalSave save = read_original_save(ByteView(bytes.data(), bytes.size()));
    const OriginalHero& o = save.hero;

    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;  // Seraphim, Ancaria, Bronze wie ein neues Spiel
    cfg.exe_path_search = true;
    game::GameSession s(vfs, cfg);
    s.load_all();
    const game::Hero& h = s.game().hero();
    const game::HeroCharacter& c = s.character();

    // Lage und Richtung.
    check(std::fabs(h.x - o.x) < 1.0 && std::fabs(h.y - o.y) < 1.0 && h.floor == o.floor,
          "Lage " + std::to_string(h.x) + ", " + std::to_string(h.y) + " Ebene " + std::to_string(h.floor) +
              " (Original " + std::to_string(o.x) + ", " + std::to_string(o.y) + " Ebene " + std::to_string(o.floor) +
              ")");
    // Die Engine führt die Richtung ungekürzt (1, 1), der Stand als Einheitsvektor.
    const double len = std::sqrt(h.dir_x * h.dir_x + h.dir_y * h.dir_y);
    check(len > 0 && std::fabs(h.dir_x / len - o.dir_x) < 0.002 && std::fabs(h.dir_y / len - o.dir_y) < 0.002,
          "Richtung " + std::to_string(h.dir_x / len) + ", " + std::to_string(h.dir_y / len) + " (Original " +
              std::to_string(o.dir_x) + ", " + std::to_string(o.dir_y) + ")");
    // Werte: Stufe, Erfahrung, Gold, Leben, Punkte.
    const HeroStats& st = o.data.stats;
    check(c.level() == st.level && c.experience() == st.experience && c.inventory().gold() == st.gold,
          "Stufe, Erfahrung, Gold wie im Original");
    check(c.health() == o.health && c.max_health() == o.max_health,
          "Leben " + std::to_string(c.health()) + " von " + std::to_string(c.max_health()) + " (Original " +
              std::to_string(o.health) + " von " + std::to_string(o.max_health) + ")");
    check(c.attribute_points() == st.attribute_points && c.skill_points() == st.skill_points &&
              c.skills_to_learn() == st.skills_to_learn,
          "freie Punkte wie im Original");
    // Attribute mit Items, verteilte Punkte, Grundwerte der Klasse.
    const std::array<int, 6> attrs = rules::attributes_of(c.sheet().stats);
    for (int i = 0; i < 6; ++i) {
        check(attrs[size_t(i)] == st.attributes[i], "Attribut " + std::to_string(i) + ": " +
                                                        std::to_string(attrs[size_t(i)]) + " (Original " +
                                                        std::to_string(st.attributes[i]) + ")");
        check(c.sheet().stats.spent[size_t(i)] == st.attribute_spent[i],
              "verteilte Punkte im Attribut " + std::to_string(i));
        check(c.sheet().stats.base[size_t(i)] == st.base_attributes[i], "Grundwert des Attributs " + std::to_string(i));
    }
    // Fertigkeiten (Platz, Stufe) und Kampfkünste.
    bool skills_same = true;
    int original_skills = 0;
    for (int slot = 0; slot < 8; ++slot) {
        if (!st.skills[slot]) continue;
        ++original_skills;
        bool found = false;
        for (const rules::SkillSlot& k : c.sheet().skills)
            found = found || (k.id == st.skills[slot] && k.level == st.skill_base[slot] + st.skill_bonus[slot]);
        skills_same = skills_same && found;
    }
    check(skills_same && int(c.sheet().skills.size()) == original_skills,
          "Fertigkeiten wie im Original (" + std::to_string(original_skills) + ")");
    // Bekannte Abweichung (docs/module-combat.md, Kampfkünste): die Vorlage der Seraphim gibt der Engine zusätzlich den
    // Zauber 18, das Original hat am Start nur 1071.
    bool arts_same = true;
    for (const HeroArt& a : st.arts) {
        bool found = false;
        for (const HeroArt& b : c.arts()) found = found || (b.kind == a.kind && b.id == a.id && b.level == a.level);
        arts_same = arts_same && found;
    }
    check(arts_same && !st.arts.empty(),
          "jede Kunst des Originals (" + std::to_string(st.arts.size()) + ") hat die Engine");
    std::vector<int> extra;
    for (const HeroArt& b : c.arts()) {
        bool known = false;
        for (const HeroArt& a : st.arts) known = known || (a.kind == b.kind && a.id == b.id);
        if (!known) extra.push_back(b.id);
    }
    check(extra.empty(), "keine Kunst mehr als im Original, auch nicht der Zauber 18 (" + std::to_string(extra.size()) +
                             " zusätzliche)");
    // Ausrüstung je Platz (Typ) und Rucksack je Zelle (Typ), der Zeiger leer.
    const std::array<uint32_t, rules::kEquipSlots> worn = c.inventory().worn_types();
    for (int slot = 0; slot < 19; ++slot) {
        uint32_t want = 0;
        for (const HeroItem& i : o.data.items)
            if (st.equipment[slot] && i.object_id == st.equipment[slot]) want = i.type;
        check(worn[size_t(slot)] == want, "Ausrüstung Platz " + std::to_string(slot) + ": " +
                                              std::to_string(worn[size_t(slot)]) + " (Original " +
                                              std::to_string(want) + ")");
    }
    size_t cells_same = 0;
    for (const BackpackCell& cell : o.data.backpack.cells) {
        const int x = int(cell.index) % o.data.backpack.width(), y = int(cell.index) / o.data.backpack.width();
        const game::InventoryItem* it = c.inventory().item(c.inventory().at_cell(x, y));
        cells_same += it && it->type == cell.type ? 1 : 0;
    }
    check(cells_same == o.data.backpack.cells.size() && cells_same > 0,
          "Rucksack: " + std::to_string(cells_same) + " von " + std::to_string(o.data.backpack.cells.size()) +
              " Zellen wie im Original");
    check(!c.inventory().held_item() && !o.held, "nichts am Zeiger");
}

// S7: Bild nach dem Laden eines Spielstands des Originals. Das Original hat GAME01.PAK (Heldin am Start, nichts
// angefasst; Bild s7-laden/s01-kapelle.png), GAME00-hand.PAK (Flügel angelegt, Trank am Zeiger; a6.png) und
// GAME00-gelaufen.PAK (Heldin nach rechts gelaufen; b5.png) geschrieben und das Bild zum Stand aufgenommen
// (tools/oracle/scenarios/saves.txt, save-state.txt). Die Engine lädt denselben Stand und zeichnet dieselbe Stelle
// (Software-Renderer, Original-Modus, Kamera auf den Helden gesetzt). a6 and b5 were taken after the inventory had been
// open, b7 (the state of GAME00-hand.PAK) with it open: the view stands where the windows left it (game/camera.h).
SACRED_TEST_DATA(scene_loaded_original_vs_oracle) {
    struct Case {
        const char* save;
        const char* image;
        const char* name;
        enum { Untouched, Closed, Open } inventory;
        bool walked;  // to the lower right after the window closed
        Rect wall;    // a part of the chapel without figures and windows
        int most;     // per mille of the whole picture that may differ (the windows themselves differ: not compared)
    };
    static const Case kCases[] = {
        {"saves/GAME01.PAK",
         "s7-laden/s01-kapelle.png",
         "load-start",
         Case::Untouched,
         false,
         {500, 150, 800, 330},
         60},
        {"saves/GAME00-hand.PAK", "s7-laden/a6.png", "load-hand", Case::Closed, false, {500, 150, 800, 330}, 60},
        {"saves/GAME00-gelaufen.PAK", "s7-laden/b5.png", "load-walked", Case::Closed, true, {500, 150, 800, 330}, 60},
        {"saves/GAME00-hand.PAK", "s7-laden/b7.png", "inventory-open", Case::Open, false, {360, 100, 640, 340}, 1000}};
    Vfs vfs(game_dir, "");
    WorldData world(vfs);
    ModelPak models(vfs.require("PAK/models.pak"));
    for (const Case& cs : kCases) {
        const std::string saves = oracle_path(game_dir, cs.save);
        const std::string image = oracle_path(game_dir, cs.image);
        if (!file_exists(saves) || !file_exists(image)) {
            std::printf("     übersprungen, Orakeldateien fehlen: %s\n", saves.c_str());
            continue;
        }
        const Image want = load_image_file(image);
        const std::vector<uint8_t> bytes = read_file(saves);
        const OriginalSave save = read_original_save(ByteView(bytes.data(), bytes.size()));
        game::SessionConfig cfg;
        cfg.exe_path_search = true;
        game::GameSession s(vfs, cfg);
        interact::Interaction in(s);
        s.load_all();
        std::vector<std::string> notes;
        std::string error;
        check(game::apply_original_save(s, save, notes, &error), std::string(cs.name) + ": Stand angewendet " + error);
        for (const std::string& n : notes) std::printf("     Hinweis: %s\n", n.c_str());
        for (int i = 0; i < 120; ++i) {  // das Spiel läuft kurz weiter, wie sechs Sekunden vor der Aufnahme
            if (!in.paused()) s.update(1.0 / 60.0);
            in.update(1.0 / 60.0);
        }

        SoftRenderer soft(1024, 768);
        scene::TexturePages pages(soft, world.textures, 1024);
        TextureArchive extra(vfs.require("PAK/texture03.pak"));
        pages.add_archive(extra);
        TextureLookup lookup;
        lookup.add_archive(&world.textures);
        lookup.add_archive(&extra);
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
        game::WindowViewOffset windows;
        if (cs.inventory != Case::Untouched) windows.update(true);
        for (int i = 0; i < 30; ++i) camera.follow(h.x, h.y, s.game().hero_height(), windows.offset());
        if (cs.inventory == Case::Closed) windows.update(false);
        for (int i = 0; i < 30; ++i) camera.follow(h.x, h.y, s.game().hero_height(), windows.offset());
        if (cs.walked) {  // she came from the upper left: the halving leaves the view a pixel short on that side
            camera.x -= 50;
            camera.y -= 50;
            for (int i = 0; i < 30; ++i) camera.follow(h.x, h.y, s.game().hero_height(), windows.offset());
        }
        if (cs.inventory == Case::Open) hud.set_inventory_open(true);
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
        dump_shots(cs.name, got, want);
        check(got.width == want.width && got.height == want.height, std::string(cs.name) + ": beide 1024 x 768");
        if (got.width != want.width || got.height != want.height) continue;

        // The shift at which the wall fits best: none, if the camera stands where the original's stood.
        int best = 1000, best_dx = 0, best_dy = 0;
        for (int dy = -90; dy <= 90; ++dy)
            for (int dx = -210; dx <= 210; ++dx) {
                int bad = 0, total = 0;
                for (int y = cs.wall.y0; y < cs.wall.y1; y += 6)
                    for (int x = cs.wall.x0; x < cs.wall.x1; x += 6) {
                        ++total;
                        bad += channel_gap(got.at(x - dx, y - dy), want.at(x, y)) > 24 ? 1 : 0;
                    }
                if (bad * 1000 / total < best) best = bad * 1000 / total, best_dx = dx, best_dy = dy;
            }
        const int whole = permille_off(got, want, Rect{0, 0, 1024, 768});
        const int wall = permille_off(got, want, cs.wall);
        std::printf("     %s: whole picture %d per mille, wall %d; best shift %d, %d (%d per mille)\n", cs.name, whole,
                    wall, best_dx, best_dy, best);
        // Measured: whole 8, 10 and 14 per mille, wall 16, 3, 5 and 1. Before the rule was known the pictures after
        // the inventory fitted only when shifted by 60 lines.
        check(best_dx == 0 && best_dy == 0, std::string(cs.name) + ": the view stands where the original's stood");
        check(wall <= 30, std::string(cs.name) + ": " + std::to_string(wall) + " per mille of the wall differ (30)");
        check(whole <= cs.most, std::string(cs.name) + ": " + std::to_string(whole) +
                                    " per mille of the picture differ (" + std::to_string(cs.most) + ")");
    }
}

// S8: Bild unterwegs. Die Protokolle des Laufs s8-walk (tools/oracle/walk.pl, Lage und Kamera des Helden aus dem
// Speicher des Originals) nennen für jede Aufnahme (s8-e1 bis s8-h2) Punkt, Ebene und Kamera zu dem Zeitpunkt, an dem
// sie gemacht wurde, auch mitten im Lauf (h1-held, h2-run). Die Engine stellt den Helden auf diesen Punkt, setzt die
// Kamera auf den Wert des Originals und zeichnet die Welt; verglichen wird das Bild ohne den Bereich um den Helden (die
// Engine zeigt ihn stehend). Die Novizin und andere Figuren stehen im Orakel an anderen Stellen und sind nicht
// ausgenommen; die Schwellen liegen entsprechend weit.
SACRED_TEST_DATA(walk_pictures_vs_oracle) {
    struct Shot {
        const char* trace;
        const char* name;
        int limit;  // Promille im Bild ohne den Bereich um den Helden
    };
    // Nur gezeigt (Schwelle 1000), nicht geprüft: s8-e1 (Held auf der Treppe vor der Kapelle: die Engine zeigt die
    // Kapelle aufgeschnitten, das Original geschlossen) und die vier Aufnahmen der Serie h (das Orakel zeigt dort ein
    // anderes, diesiges Licht, Ursache nicht geklärt: Tageszeit oder Wetter); auf allen brennen die Feuerschalen, die
    // die Engine nicht zündet (docs/abweichungen.md).
    static const Shot kShots[] = {{"e1.trace", "s8-e1", 1000},      {"e1.trace", "s8-e2", 60},
                                  {"f1.trace", "s8-f1", 80},        {"f1.trace", "s8-f2", 50},
                                  {"f1.trace", "s8-f3", 60},        {"g1.trace", "s8-g1", 60},
                                  {"h1.trace", "s8-h1-held", 1000}, {"h1.trace", "s8-h1", 1000},
                                  {"h1.trace", "s8-h2-run", 1000},  {"h1.trace", "s8-h2", 1000}};
    Vfs vfs(game_dir, "");
    WorldData world(vfs);
    ModelPak models(vfs.require("PAK/models.pak"));
    for (const Shot& sh : kShots) {
        const std::string trace_path = oracle_path(game_dir, std::string("s8-walk/") + sh.trace);
        const std::string image_path = oracle_path(game_dir, std::string("s8-walk/") + sh.name + ".png");
        if (!file_exists(trace_path) || !file_exists(image_path)) {
            std::printf("     übersprungen, Orakeldateien fehlen: %s\n", trace_path.c_str());
            continue;
        }
        // Letzte Zeile des Helden (Kennung 1) vor der Aufnahme.
        const std::vector<uint8_t> raw = read_file(trace_path);
        const std::string text(raw.begin(), raw.end());
        double px = 0, py = 0;
        int floor = 0, cam_x = 0, cam_y = 0;
        bool have = false;
        size_t pos = 0;
        while (pos < text.size()) {
            size_t end = text.find('\n', pos);
            if (end == std::string::npos) end = text.size();
            const std::string line = text.substr(pos, end - pos);
            pos = end + 1;
            if (line.find(std::string("# shot ") + sh.name) != std::string::npos &&
                line.find("# shot ") != std::string::npos &&
                line.size() == line.find("# shot ") + 7 + std::strlen(sh.name))
                break;
            unsigned long long ms = 0;
            int id = 0, f = 0, cx = 0, cy = 0;
            double x = 0, y = 0;
            const char* p = std::strstr(line.c_str(), " p=");
            if (std::sscanf(line.c_str(), "%llu %d", &ms, &id) == 2 && id == 1 && p &&
                std::sscanf(p, " p=%lf,%lf f=%d", &x, &y, &f) == 3) {
                px = x, py = y, floor = f, have = true;
                if (const char* c = std::strstr(line.c_str(), " cam=")) {
                    if (std::sscanf(c, " cam=%d,%d", &cx, &cy) == 2) cam_x = cx, cam_y = cy;
                }
            }
        }
        check(have && cam_x != 0, std::string(sh.name) + ": Lage und Kamera im Protokoll");
        if (!have) continue;
        const Image want = load_image_file(image_path);

        game::SessionConfig cfg;
        cfg.exe_path_search = true;
        game::GameSession s(vfs, cfg);
        interact::Interaction in(s);
        s.load_all();
        {
            game::Game& g = s.game();
            const game::CellPos cell{game::unit_to_cell(px), game::unit_to_cell(py), floor};
            g.place_hero(cell);
            game::Hero hero = g.hero();
            hero.x = px;
            hero.y = py;
            auto states = g.building_states();
            if (floor == 0) {  // draußen: alle Gebäude geschlossen (das Original schließt sie beim Verlassen)
                for (auto& kv : states) kv.second = 1;
                hero.building = 0;
            }
            g.restore(hero, states);
            s.sectors().set_center(cell.x >> 6, cell.y >> 6);
            s.run_pending_sectors();
        }
        for (int i = 0; i < 60; ++i) {
            if (!in.paused()) s.update(1.0 / 60.0);
            in.update(1.0 / 60.0);
        }

        SoftRenderer soft(1024, 768);
        scene::TexturePages pages(soft, world.textures, 1024);
        TextureArchive extra(vfs.require("PAK/texture03.pak"));
        pages.add_archive(extra);
        TextureLookup lookup;
        lookup.add_archive(&world.textures);
        lookup.add_archive(&extra);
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

        game::View v;
        v.width = 1024;
        v.height = 768;
        v.zoom = 1;
        v.cam_x = cam_x;
        v.cam_y = cam_y;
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
            hud.draw(ui, s.character(), 480.0);
            soft.end_frame(&got);
        }
        dump_shots(sh.name, got, want);
        check(got.width == want.width && got.height == want.height, std::string(sh.name) + ": beide 1024 x 768");
        if (got.width != want.width || got.height != want.height) continue;
        const std::vector<Rect> mask = {{440, 250, 590, 450}};
        const int whole = permille_off(got, want, Rect{0, 0, 1024, 768}, mask);
        std::string grid;
        for (int gy = 0; gy < 3; ++gy)
            for (int gx = 0; gx < 4; ++gx)
                grid += " " + std::to_string(permille_off(
                                  got, want, Rect{gx * 256, gy * 256, gx * 256 + 256, gy * 256 + 256}, mask));
        std::printf("     %s (Held %.0f, %.0f Ebene %d, Kamera %d, %d): %d Promille, Felder (4 x 3):%s\n", sh.name, px,
                    py, floor, cam_x, cam_y, whole, grid.c_str());
        check(whole <= sh.limit, std::string(sh.name) + ": " + std::to_string(whole) +
                                     " von 1000 Pixeln weichen ab (höchstens " + std::to_string(sh.limit) + ")");
    }
}

// S10: Werte-Fenster, Ausrüstung und Rucksack nach dem Laden von GAME00-gelaufen.PAK (Seraphim, Flügel angelegt, ein
// Trank in Zelle (6, 3); tools/oracle/scenarios/save-state.txt) gegen das Orakelbild s7-laden/b7.png (Inventar offen).
// The world behind the windows and the place of the view are compared in scene_loaded_original_vs_oracle; here the
// engine draws only the interface on black. Verglichen werden deshalb die Zahlen des Statistikfensters mit denen des
// Bildes und die Lage der Tränke im Raster. Nicht gleich sind Schrift (das Original nimmt eine andere Schriftart und
// setzt die Zeilen 1 bis 4 Pixel tiefer), die Flügel (Textur), die Reiter und die Farbe der Rasterlinien (Bilder unter
// ~/.claude/screenshots/re-sacredgold/3417, docs/plan.md S10).
SACRED_TEST_DATA(hud_stats_inventory_vs_oracle) {
    const std::string saves = native_oracle_path(game_dir, "saves/GAME00-gelaufen.PAK", __func__);
    const std::string image = native_oracle_path(game_dir, "s7-laden/b7.png", __func__);
    if (saves.empty() || image.empty()) return;
    const Image want = load_image_file(image);
    const std::vector<uint8_t> bytes = read_file(saves);
    const OriginalSave save = read_original_save(ByteView(bytes.data(), bytes.size()));
    // Run alone, no earlier case has registered the game's fonts: Windows would draw the writing in another face.
    fonts_registered(game_dir);

    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.exe_path_search = true;
    game::GameSession s(vfs, cfg);
    s.load_all();
    std::vector<std::string> notes;
    std::string error;
    check(game::apply_original_save(s, save, notes, &error), "Stand angewendet: " + error);

    ModelPak models(vfs.require("PAK/models.pak"));
    SoftRenderer soft(1024, 768);
    TextureArchive tex(vfs.require("PAK/texture.pak"));
    TextureArchive extra(vfs.require("PAK/texture03.pak"));
    TextureLookup lookup;
    lookup.add_archive(&tex);
    lookup.add_archive(&extra);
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
    game::HeroCharacter& hero = s.character();
    hud.set_inventory_open(true, &hero);

    Image got;
    for (int frame = 0; frame < 3; ++frame) {
        soft.begin_frame(0xff000000u);
        ui.begin(&soft, UiScale(), UiInput());
        soft.set_filter(TextureFilter::Linear);
        hud.draw(ui, hero, 480.0);
        soft.end_frame(&got);
    }
    dump_shots("inventory-b7", got, want);
    check(got.width == want.width && got.height == want.height, "beide 1024 x 768");
    if (got.width != want.width || got.height != want.height) return;

    // Die Zahlen des Statistikfensters, wie sie das Orakelbild zeigt (b7, abgelesen): Stufe 1, Leben 119/119, noch 300
    // Erfahrung bis zur nächsten Stufe, Angriff 32, Abwehr 26, Waffe 30-33, Widerstand 16, Gold 0, keine freien Punkte.
    const hud::StatsView v = hud::stats_view(hero);
    check(v.level == 1, "Stufe 1");
    check(v.health == 119 && v.max_health == 119, "Leben 119/119");
    check(v.to_next == 300, "noch " + std::to_string(v.to_next) + " Erfahrung bis zur nächsten Stufe (Original 300)");
    check(v.attack == 32 && v.defense == 26,
          "Angriff " + std::to_string(v.attack) + ", Abwehr " + std::to_string(v.defense) + " (Original 32, 26)");
    check(v.damage_min == 30 && v.damage_max == 33,
          "Waffe " + std::to_string(v.damage_min) + "-" + std::to_string(v.damage_max) + " (Original 30-33)");
    check(v.hit_chance == 0, "To Hit " + std::to_string(v.hit_chance) + " % (original 0 %, no foe killed)");
    check(v.art_min == 26 && v.art_max == 28,
          "Combat Arts " + std::to_string(v.art_min) + "-" + std::to_string(v.art_max) + " (original 26-28)");
    check(v.resist_sum == 16, "Widerstand " + std::to_string(v.resist_sum) + " (Original 16)");
    check(v.gold == 0 && v.skill_points == 0, "Gold 0, keine freien Fertigkeitspunkte");
    check(v.skills.size() == 2 && v.skills[0].level == 1 && v.skills[1].level == 1, "zwei Fertigkeiten auf Stufe 1");

    // The writing of To Hit, 0 %, Combat Arts, the skill points 0 and Gold 0 begins and ends at the same columns.
    auto writing = [](const Image& img, const Rect& r) {
        int x0 = r.x1, x1 = r.x0;
        for (int y = r.y0; y < r.y1; ++y)
            for (int x = r.x0; x < r.x1; ++x)
                if ((img.at(x, y) >> 16 & 0xff) > 200 && (img.at(x, y) >> 8 & 0xff) > 200) {
                    x0 = (std::min)(x0, x);
                    x1 = (std::max)(x1, x);
                }
        return std::pair<int, int>(x0, x1);
    };
    for (const Rect& r : {Rect{840, 267, 908, 286}, Rect{840, 287, 908, 304}, Rect{840, 329, 908, 346},
                          Rect{886, 52, 906, 71}, Rect{735, 369, 840, 386}}) {
        const auto a = writing(got, r), b = writing(want, r);
        std::printf("     row %d: engine %d-%d, original %d-%d\n", r.y0, a.first, a.second, b.first, b.second);
        check(a.second > a.first && std::abs(a.first - b.first) <= 3 && std::abs(a.second - b.second) <= 3,
              "writing in the row " + std::to_string(r.y0));
    }

    // Lage der roten Tränke im Raster: Schwerpunkt der kräftig roten Pixel im Bereich des Rucksacks (Spalte 0 mit zwei
    // Tränken und die Zelle (6, 3)), Engine und Orakel höchstens drei Pixel auseinander.
    auto red_centroid = [](const Image& img, const Rect& r, int* cx, int* cy) {
        long sx = 0, sy = 0, n = 0;
        for (int y = r.y0; y < r.y1; ++y)
            for (int x = r.x0; x < r.x1; ++x) {
                const uint32_t p = img.at(x, y);
                if (int((p >> 16) & 255) > 150 && int((p >> 8) & 255) < 70 && int(p & 255) < 70) {
                    sx += x;
                    sy += y;
                    ++n;
                }
            }
        *cx = n ? int(sx / n) : -1;
        *cy = n ? int(sy / n) : -1;
        return n;
    };
    const Rect potions[] = {{0, 420, 32, 485}, {192, 485, 225, 525}};
    for (const Rect& r : potions) {
        int ax = 0, ay = 0, bx = 0, by = 0;
        const long na = red_centroid(got, r, &ax, &ay), nb = red_centroid(want, r, &bx, &by);
        check(na > 20 && nb > 20 && std::abs(ax - bx) <= 3 && std::abs(ay - by) <= 3,
              "Trank bei " + std::to_string(r.x0) + ", " + std::to_string(r.y0) + ": Engine " + std::to_string(ax) +
                  ", " + std::to_string(ay) + ", Orakel " + std::to_string(bx) + ", " + std::to_string(by));
    }
    // Der Rucksack der Engine hat dieselben Gegenstände in denselben Zellen wie der Stand.
    const game::HeroInventory& inv = hero.inventory();
    const game::InventoryItem* moved = inv.item(inv.at_cell(6, 3));
    check(moved && moved->type == 5171, "Trank in Zelle (6, 3)");
}

// S3: Laden aus dem Hauptmenü mit einem Spielstand des Originals (Orakelbild s7-live/menu-load-filled.png: "Chapel
// Test", GAME01.PAK, 12/6/2026 21:46, Bild). Die Engine zeigt denselben Stand aus <spiel>/../oracle/saves/GAME01.PAK in
// der Liste (Name, Datei, Datumszeile im Format der Orakelmaschine US, Bild); Schrift wie in den anderen Fenstern an
// den Kanten der Wörter, das Vorschaubild und die gewählte Zeile an Pixeln. Das Datum des Orakels ist in der Datei
// gespeichert; die Engine formatiert es mit dem Kurzformat des Rechners, hier fest als M/T/JJJJ.
SACRED_TEST_DATA(ui_load_filled_vs_oracle) {
    const std::string saves = oracle_path(game_dir, "saves/GAME01.PAK");
    const std::string image = oracle_path(game_dir, "s7-live/menu-load-filled.png");
    if (!file_exists(saves) || !file_exists(image)) {
        std::printf("     übersprungen, Orakeldateien fehlen: %s\n", saves.c_str());
        return;
    }
    const Image want = load_image_file(image);
    const std::vector<uint8_t> bytes = read_file(saves);
    OriginalSaveInfo info = read_original_save_info(ByteView(bytes.data(), bytes.size()));
    fonts_registered(game_dir);
    const GameData& gd = game_data(game_dir);
    Vfs vfs(game_dir, "");
    TextureArchive tex(path_join(game_dir, "PAK/texture.pak"));
    SoftRenderer soft(1024, 768);
    FrontendAssets assets(vfs, soft, tex);
    FontCache cache;
    FrontendData data;
    data.texts = &gd.texts;
    data.heroes = &gd.heroes;
    Frontend fe(Look::Underworld, cache, data);
    fe.set_original_mode(true);
    fe.set_assets(&assets);
    UiSettings st;
    st.opt.sound_quality = 1;
    fe.set_settings(st);
    SaveInfo entry;
    entry.slot = 1001;
    entry.name = info.name;
    entry.file = "GAME01.PAK";
    char hm[16];
    std::snprintf(hm, sizeof(hm), "%02d:%02d", info.written.hour, info.written.minute);
    entry.date = fe.text("UI_DATE_DATE") + " " + std::to_string(info.written.month) + "/" +
                 std::to_string(info.written.day) + "/" + std::to_string(info.written.year) + " - " +
                 fe.text("UI_DATE_TIME") + " " + hm;
    entry.picture = std::move(info.picture);
    entry.read_only = true;
    fe.open_saves(false);
    fe.set_saves({entry});
    Image got;
    for (int i = 0; i < 3; ++i) {
        UiInput in;
        in.dt = 1.0;
        soft.begin_frame(0xff000000u);
        fe.frame(&soft, 1024, 768, in);
        soft.end_frame(&got);
    }
    dump_shots("load-filled", got, want);
    check(got.width == want.width && got.height == want.height, "beide 1024 x 768");
    if (got.width != want.width || got.height != want.height) return;
    // Zeile mit dem Spielstand: Bild (72, 312) 128 x 96 und die drei Felder; die übrigen Zeilen sind leer wie in m07.
    const int picture = permille_off(got, want, Rect{72, 312, 200, 408});
    const int row = permille_off(got, want, Rect{236, 312, 678, 408});
    const int whole = permille_off(got, want, Rect{0, 0, 1024, 768}, {{955, 745, 1024, 768}});
    std::printf("     Vorschaubild %d, Zeile %d, ganzes Bild %d Promille\n", picture, row, whole);
    check(picture <= 20, "Vorschaubild wie im Orakel (" + std::to_string(picture) + " Promille weichen ab)");
    check(row <= 120, "Zeile mit Name, Datei und Datum wie im Orakel (" + std::to_string(row) + " Promille)");
    check(whole <= 50, "ganzes Bild: " + std::to_string(whole) + " von 1000 Pixeln weichen ab (höchstens 50)");
}

// S5: Ladebild des neuen Spiels in den fünf Aufnahmen, die der native Lauf vom Laden macht (slice1a p05-laden-000 bis
// -004, alle 0,5 s nach dem Klick auf Start Game): zweimal "Mixloader" (leer, dann ohne sichtbare Füllung), zweimal
// "Initgame" bei 45 und 77 Pixeln Füllung, "Scripts" bei 755. Die Zeitpunkte hängen vom Lauf ab: nach einer neuen
// Aufnahme die Zuordnung am Bild prüfen. Ausgenommen ist nur der Schriftzug im Balken.
SACRED_TEST_DATA(ui_newgame_loading_phases_vs_oracle) {
    struct Phase {
        const char* file;
        const char* step;
        float progress;
    };
    static const Phase kPhases[] = {{"slice1a/p05-laden-000.png", "Mixloader", 0.0f},
                                    {"slice1a/p05-laden-001.png", "Mixloader", 0.0f},
                                    {"slice1a/p05-laden-002.png", "Initgame", 0.029f},
                                    {"slice1a/p05-laden-003.png", "Initgame", 0.0705f},
                                    {"slice1a/p05-laden-004.png", "Scripts", 0.955f}};
    fonts_registered(game_dir);
    const GameData& gd = game_data(game_dir);
    Vfs vfs(game_dir, "");
    TextureArchive tex(path_join(game_dir, "PAK/texture.pak"));
    SoftRenderer soft(1024, 768);
    FrontendAssets assets(vfs, soft, tex);
    FontCache cache;
    FrontendData data;
    data.texts = &gd.texts;
    data.heroes = &gd.heroes;
    Frontend fe(Look::Underworld, cache, data);
    fe.set_original_mode(true);
    fe.set_assets(&assets);
    for (const Phase& ph : kPhases) {
        const std::string path = native_oracle_path(game_dir, ph.file, __func__);
        if (path.empty()) continue;
        const Image want = load_image_file(path);
        fe.open(Screen::Loading);
        fe.set_loading_progress(ph.progress);
        fe.set_loading_step(ph.step);
        Image got;
        soft.begin_frame(0xff000000u);
        fe.frame(&soft, 1024, 768, UiInput());
        soft.end_frame(&got);
        dump_shots("loading-" + std::to_string(&ph - kPhases), got, want);
        const int outside = permille_off(got, want, Rect{0, 0, 1024, 768}, {{412, 700, 612, 735}});
        check(outside == 0, std::string(ph.file) + " außerhalb des Schriftzugs gleich dem Orakel (" +
                                std::to_string(outside) + " Promille weichen ab)");
    }
}

// S3: Hauptmenü nach "Back" aus der Heldenwahl (h15) und der Feldzug Underworld ohne Heldendateien (h16, h17: acht
// freie Sockel, ein Klick auf einen freien Sockel ändert nichts). Original-Modus, 1024 x 768. Das Hauptmenü ohne die
// Masken von tools/oracle/masks.txt (Kreis mit den schimmernden Einträgen, Wasser), dazu Zeiger und Versionszeile.
SACRED_TEST_DATA(ui_campaign_screens_vs_oracle) {
    fonts_registered(game_dir);
    const GameData& gd = game_data(game_dir);
    Vfs vfs(game_dir, "");
    TextureArchive tex(path_join(game_dir, "PAK/texture.pak"));
    SoftRenderer soft(1024, 768);
    TextureArchive tex03(vfs.require("PAK/texture03.pak"));
    ModelPak models(vfs.require("PAK/models.pak"));
    TextureLookup lookup;
    lookup.add_archive(&tex);
    lookup.add_archive(&tex03);
    FrontendAssets assets(vfs, soft, tex);
    assets.enable_figures(&models, &lookup, &gd.items);
    FontCache cache;
    FrontendData data;
    data.texts = &gd.texts;
    data.heroes = &gd.heroes;
    data.weapons = &gd.weapons;
    data.items = &gd.items;
    const std::vector<HeroSave> no_saves;
    data.hero_saves = &no_saves;
    Frontend fe(Look::Underworld, cache, data);
    fe.set_original_mode(true);
    fe.set_assets(&assets);
    UiSettings st;
    st.opt.sound_quality = 1;  // Tonqualität wie im Orakel (2D, ohne 3D-Karte)
    fe.set_settings(st);

    Image got;
    auto frames = [&](int n, double dt, float mx, float my, bool press) {
        for (int i = 0; i < n; ++i) {
            UiInput in;
            in.dt = dt;
            in.mouse_x = mx;
            in.mouse_y = my;
            in.mouse_down = in.mouse_pressed = press && i == 0;
            soft.begin_frame(0xff000000u);
            fe.frame(&soft, 1024, 768, in);
            soft.end_frame(&got);
        }
    };
    auto compare = [&](const std::string& file, const std::string& name, const std::vector<Rect>& mask, int limit) {
        const std::string path = oracle_path(game_dir, file);
        check(file_exists(path), "Orakel-Bild vorhanden: " + path);
        if (!file_exists(path)) return;
        const Image want = load_image_file(path);
        dump_shots(name, got, want);
        const int whole = permille_off(got, want, Rect{0, 0, 1024, 768}, mask);
        std::printf("     %s: %d Promille\n", file.c_str(), whole);
        check(whole <= limit, name + ": " + std::to_string(whole) + " von 1000 Pixeln weichen ab (höchstens " +
                                  std::to_string(limit) + ")");
    };
    const std::vector<Rect> cursor_version = {{990, 590, 1024, 630}, {955, 745, 1024, 768}};

    fe.open(Screen::Main);
    frames(3, 1.0, 1000, 600, false);  // die Zeilen blenden ein
    std::vector<Rect> menu_mask = cursor_version;
    menu_mask.push_back({352, 256, 672, 544});
    menu_mask.push_back({0, 512, 1024, 768});
    compare("heroes/h15-nach-back.png", "menu-after-back", menu_mask, 5);

    // Water, the fade of the "<empty>" labels and the one pixel seams of the frame differ from run to run (see
    // ui_hero_choice_vs_oracle): measured 31 and 33 per mille.
    constexpr int kMovingScene = 35;
    fe.open_hero_list();
    frames(3, 0.02, 1000, 600, false);
    compare("heroes/h16-underworld-ohne-helden.png", "uw-no-heroes", cursor_version, kMovingScene);
    frames(1, 0.02, 221, 450, true);
    frames(3, 0.02, 1000, 600, false);
    check(fe.hero_chosen() < 0, "freier Sockel: keine Wahl");
    compare("heroes/h17-underworld-leerer-platz.png", "uw-empty-slot", cursor_version, kMovingScene);
}

// S5: the intro film against the 15 pictures of the burst p05-intro (one every 10 s of wall time, the film ran at about
// 6 s per picture). The moments were searched once: the best picture of the whole film per recording, the neighbouring
// pictures are far off. The recording was made without COMPAT_VIDEO (tools/oracle/native/run.py strips it, else the
// hook sees no film), so the film is placed that way.
SACRED_TEST_DATA(intro_film_vs_oracle) {
    // Film time of each recording. Measured on Windows with DirectShow, permille of the pixels that differ by more
    // than 24 in a channel: 1 for the first (almost black) picture, 0 for the other fourteen.
    static const double moments[15] = {0.28,  8.40,  14.16, 20.08, 26.00, 31.92, 37.84, 43.84,
                                       49.96, 56.28, 62.68, 68.96, 75.20, 81.64, 87.96};
    constexpr int kLimit = 2;
    std::vector<Image> want;
    for (int i = 0; i < 15; ++i) {
        char file[64];
        std::snprintf(file, sizeof(file), "slice1a/p05-intro-%03d.png", i);
        const std::string path = native_oracle_path(game_dir, file, __func__);
        if (path.empty()) return;
        want.push_back(load_image_file(path));
    }
    std::string why;
    if (!movies_available(&why)) {
        std::printf("     skipped %s: films cannot be played (%s)\n", __func__, why.c_str());
        return;
    }
    MoviePlayer player;
    MovieOpenOptions opt;
    opt.audio = MovieAudio::Off;
    opt.realtime = false;
    check(player.open(path_join(game_dir, "movie/Intro.wmv"), opt, &why), "intro: opens " + why);
    if (!player.is_open()) return;

    SoftRenderer soft(1024, 768);
    Image frame, got;
    TextureId tex = 0;
    for (int i = 0; i < 15; ++i) {
        const std::string name = "intro-" + std::to_string(i);
        if (!player.grab_frame_at(moments[i], frame, nullptr, &why)) {
            check(false, name + ": " + why);
            continue;
        }
        if (!tex)
            tex = soft.create_texture(frame);
        else
            soft.update_texture(tex, frame);
        soft.begin_frame(0xff000000u);
        draw_film(soft, tex, FilmPlacement::Shifted);
        soft.end_frame(&got);
        dump_shots(name, got, want[i]);
        const int off = permille_off(got, want[i], Rect{0, 0, 1024, 768});
        std::printf("     p05-intro-%03d at %.2f s: %d permille\n", i, moments[i], off);
        check(off <= kLimit, name + ": " + std::to_string(off) + " of 1000 pixels differ");
    }
}
