// Prüfansicht Spiel (Meilenstein 3 und 6): "sacred.exe -preview game [-cell x,y] [-floor n] [-zoom z]
//   [-script "..."] [-no-hero] [-no-stream] [-slots n]".
// Welt über den Renderer (engine/scene, Direct3D 9 oder GDI), Sektoren und Texturen im Hintergrund nachgeladen, der
// Held (Seraphim, Templates/Hero00.ptx, Modell SERAPHIM) an der Startzelle aus dem Startskript, Laufen per
// Linksklick (gehalten: alle 0,1 s neu, wie das Original nach 0,4 s), Kamera folgt.
// Tasten: Pfeile/WASD Kamera (Folgen aus), F Folgen an, Bild auf/ab oder Mausrad Zoom, 0 Zoom zurück,
// F1 bis F4 Bodenauflagen, Statics, Schatten, Flüssigkeiten, Esc beendet. -script: engine/game/test_script.h.
#include "platform/clock.h"
#include "platform/os.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <string>
#include <vector>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "core/file.h"
#include "core/image.h"
#include "core/log.h"
#include "display.h"
#include "game/game.h"
#include "game/start.h"
#include "game/terrain.h"
#include "game/test_script.h"
#include "model/mdl.h"
#include "platform/window.h"
#include "preview.h"
#include "scene/scene_model.h"
#include "scene/streamer.h"
#include "scene/world_scene.h"
#include "world/world.h"

namespace sacred {
namespace {

bool parse_pair(const char* s, int& a, int& b) {
    return s && std::sscanf(s, "%d,%d", &a, &b) == 2;
}

std::shared_ptr<const GrnFile> load_motion(const ModelPak& pak, const MdlEntry& model, int slot) {
    const int m = pak.motion_entry(model.slots[size_t(slot)]);
    if (m <= 0) return nullptr;
    const std::vector<uint8_t> data = pak.read_grn(uint32_t(m));
    log_line("Bewegung Platz %d: %s", slot, pak.entry(uint32_t(m)).name.c_str());
    return std::make_shared<GrnFile>(parse_grn(ByteView(data.data(), data.size())));
}

// Mouse, keys and script steps of the preview: walking, camera and zoom.
struct PreviewControl {
    game::Terrain& terrain;
    game::Game& game;
    game::View& view;
    double zoom_base = 1.0;
    bool follow = true;
    bool prev_left = false, prev_keys[4] = {}, prev_zin = false, prev_zout = false;
    double press_time = -1, reorder = 0;

    bool click_at(double mx, double my) {
        game::CellPos c;
        if (!game::screen_to_cell(terrain, view, mx, my, game.hero().floor, c)) return false;
        const bool ok = game.walk_to_cell(c);
        log_line("Klick %.0f,%.0f -> Zelle %d,%d Ebene %d: %s (%zu Zellen%s%s)", mx, my, c.x, c.y, c.floor,
                 ok ? "Weg" : "kein Weg", game.last_path().cells.size(), game.last_path().straight ? ", gerade" : "",
                 game.last_path().partial ? ", Teilweg" : "");
        return ok;
    }

    // The steps of the test script that are due; true: quit.
    bool play(const std::vector<game::ScriptStep>& steps, std::vector<std::string>& shots) {
        bool quit = false;
        for (const game::ScriptStep& s : steps) {
            switch (s.kind) {
                case game::ScriptStep::Kind::Click:
                    click_at(s.v[0], s.v[1]);
                    break;
                case game::ScriptStep::Kind::Cell: {
                    double px = 0, py = 0;
                    game::cell_to_screen(terrain, view, int(s.v[0]), int(s.v[1]), game.hero().floor, px, py);
                    click_at(px, py);
                    break;
                }
                case game::ScriptStep::Kind::Walk: {
                    const bool ok =
                        game.walk_to_cell(game::CellPos{int(s.v[0]), int(s.v[1]), s.count > 2 ? int(s.v[2]) : -1});
                    log_line("walk %d,%d: %s", int(s.v[0]), int(s.v[1]), ok ? "Weg" : "kein Weg");
                    break;
                }
                case game::ScriptStep::Kind::Hero:
                    game.place_hero(game::CellPos{int(s.v[0]), int(s.v[1]), s.count > 2 ? int(s.v[2]) : 0});
                    break;
                case game::ScriptStep::Kind::Camera:
                    follow = false;
                    view.center_on_units(game::cell_center_units(int(s.v[0])), game::cell_center_units(int(s.v[1])));
                    break;
                case game::ScriptStep::Kind::Follow:
                    follow = true;
                    break;
                case game::ScriptStep::Kind::Zoom:
                    view.zoom = (std::max)(0.25, s.v[0]);
                    break;
                case game::ScriptStep::Kind::Shot:
                    shots.push_back(s.text);
                    break;
                case game::ScriptStep::Kind::Quit:
                    quit = true;
                    break;
            }
        }
        return quit;
    }

    // Maus: Linksklick läuft, gehalten nach 0,4 s alle 0,1 s neu (OpenSacred docs/re/movement.md "The hero's orders
    // and its stop", 0x60F130).
    void mouse(const Window& window, bool manual, double game_time, double dt) {
        const bool left = manual && window.mouse_left() && window.mouse_seen();
        if (left && !prev_left) {
            press_time = game_time;
            reorder = 0;
            click_at(window.mouse_x() + 0.5, window.mouse_y() + 0.5);
        } else if (left && game_time - press_time > 0.4) {
            reorder -= dt;
            if (reorder <= 0) {
                reorder = 0.1;
                click_at(window.mouse_x() + 0.5, window.mouse_y() + 0.5);
            }
        }
        prev_left = left;
    }

    void keys(Window& window, bool manual, double dt, scene::WorldScene& scene) {
        auto key = [&](int vk) { return manual && window.key_down(vk); };
        const double cam_speed = (key(VK_SHIFT) ? 3000.0 : 900.0) / view.zoom;
        double mx = 0, my = 0;
        if (key(VK_LEFT) || key('A')) mx -= 1;
        if (key(VK_RIGHT) || key('D')) mx += 1;
        if (key(VK_UP) || key('W')) my -= 1;
        if (key(VK_DOWN) || key('S')) my += 1;
        if (mx != 0 || my != 0) {
            follow = false;
            view.cam_x += mx * cam_speed * dt;
            view.cam_y += my * cam_speed * dt;
        }
        if (key('F')) follow = true;
        const bool zin = key(VK_PRIOR), zout = key(VK_NEXT);
        if (zin && !prev_zin) view.zoom = (std::min)(4.0, view.zoom * 1.25);
        if (zout && !prev_zout) view.zoom = (std::max)(0.25, view.zoom / 1.25);
        prev_zin = zin;
        prev_zout = zout;
        if (key('0')) view.zoom = zoom_base;
        const int wheel = window.take_wheel();  // Mausrad (Window, WM_MOUSEWHEEL)
        if (manual && wheel != 0)
            view.zoom = (std::max)(0.25, (std::min)(4.0, view.zoom * std::pow(1.1, wheel / 120.0)));
        bool* toggles[4] = {&scene.draw_floors, &scene.draw_statics, &scene.draw_shadows, &scene.draw_liquids};
        for (int i = 0; i < 4; ++i) {
            const bool k = key(VK_F1 + i);
            if (k && !prev_keys[i]) *toggles[i] = !*toggles[i];
            prev_keys[i] = k;
        }
    }
};

// Bilder pro Sekunde über Fenster von 2 s, längste Bildzeit (Ruckler) und Nachladen beim Zeichnen. Die ersten 10
// Bilder (erster Aufbau mit Laden) zählen nicht.
struct FrameMeter {
    int frames = 0, total_frames = 0;
    double window_start = 0, worst = 0, sum_ms = 0;
    double fps = 0;
    int sync_total = 0;

    // true: a window of 2 s is full, fps is new.
    bool count(double now, double frame_ms, const scene::SceneStats& st) {
        if (++total_frames <= 10) {
            window_start = now;
            return false;
        }
        sync_total += st.sync_sectors + st.sync_textures;
        ++frames;
        sum_ms += frame_ms;
        worst = (std::max)(worst, frame_ms);
        if (now - window_start < 2.0) return false;
        fps = frames / (now - window_start);
        return true;
    }

    void restart(double now) {
        frames = 0;
        sum_ms = 0;
        worst = 0;
        sync_total = 0;
        window_start = now;
    }
};

int preview_game(const Options& opt, const Vfs& vfs) {
    Clock load_clock;
    WorldData world(vfs);
    game::SectorStore store(vfs);
    game::Terrain terrain(store);

    // Held aus der Vorlage, Start aus dem Startskript.
    // Templates/Hero01.ptx ist die Seraphim (belegt in docs/module-gamedata.md, Klasse 1, Typ 7901 rechts).
    const char* tpl = arg_value("-template");
    const game::HeroSetup setup = game::load_hero_setup(vfs, tpl ? std::atoi(tpl) : 1);
    game::HeroConfig cfg;
    cfg.run_speed = setup.run_speed;
    cfg.walk_speed = setup.walk_speed;
    cfg.clip_rate = setup.clip_rate;
    log_line("Held: Klasse %u, Laufen %u, GameSpeed %.2f, Takt %.0f -> %.0f Einheiten/s, Takt der Bewegung %.3f",
             setup.hero_class, setup.run_table, setup.game_speed, setup.pace, cfg.run_speed, cfg.clip_rate);
    const game::StartPosition start = game::read_start_position(path_join(vfs.game_dir(), setup.script_tree));
    game::CellPos start_cell{3236, 2511, 1};
    if (start.found) start_cell = game::CellPos{start.x, start.y, start.floor};
    log_line("Startskript %s: StartPosition %s (%d, %d, Ebene %d) in %.2f s", setup.script_tree.c_str(),
             start.found ? "gefunden" : "fehlt", start_cell.x, start_cell.y, start_cell.floor, start.seconds);
    int a = 0, b = 0;
    if (parse_pair(arg_value("-cell"), a, b)) start_cell = game::CellPos{a, b, 0};
    if (const char* f = arg_value("-floor")) start_cell.floor = std::atoi(f);

    game::Game game(terrain, cfg);
    game.place_hero(start_cell);

    // Modell und Bewegungen (Platz 1 Stehen, 40 Laufen mit bloßen Händen, OpenSacred docs/re/motions.md "The
    // slots of the actions"; die Waffe wird noch nicht gezeichnet, deshalb Klasse 0).
    ModelPak models(vfs.require("PAK/models.pak"));
    const int mi = models.find(setup.model);
    if (mi < 0) throw std::runtime_error("Modell " + setup.model + " fehlt in models.pak");
    const MdlEntry& me = models.entry(uint32_t(mi));
    const std::vector<uint8_t> grn = models.read_grn(uint32_t(mi));
    scene::SceneModel hero_model(parse_grn(ByteView(grn.data(), grn.size())), me.scale[0]);
    std::shared_ptr<const GrnFile> stand = load_motion(models, me, 1), run = load_motion(models, me, 40);
    TextureLookup lookup;
    lookup.add_archive(&world.textures);
    const bool show_hero = !arg_flag("-no-hero");

    Window window("Sacred Gold (re-sacredgold): Spiel", opt.width, opt.height);
    DisplayControl display(opt);
    std::unique_ptr<Renderer> renderer = display.open(window);
    const char* slots_arg = arg_value("-slots");
    scene::TexturePages pages(*renderer, world.textures, slots_arg ? std::atoi(slots_arg) : 1024);
    std::unique_ptr<scene::Streamer> streamer;
    if (!arg_flag("-no-stream")) streamer = std::make_unique<scene::Streamer>(vfs);
    scene::WorldScene scene(*renderer, world, store, pages, streamer.get());
    scene.building_state = [&](uint32_t bi) { return game.building_state(bi); };
    if (const char* lin = arg_value("-linear")) scene.linear_above = std::atof(lin);
    // Seiten vorab: 1080p braucht 6 bis 7, 4K mit Zoom 1 bis 9 (Messung in docs/module-game.md).
    pages.reserve(renderer->height() > 1440 ? 10 : 8, 1);
    log_line("Spiel geladen in %.2f s", load_clock.seconds());

    game::View view;
    view.width = renderer->width();
    view.height = renderer->height();
    const char* zoom_arg = arg_value("-zoom");
    double zoom_base = zoom_arg ? (std::max)(0.25, std::atof(zoom_arg)) : game::default_zoom(view.height);
    view.zoom = zoom_base;
    view.center_on_units(game.hero().x, game.hero().y);
    PreviewControl control{terrain, game, view, zoom_base};

    std::unique_ptr<game::TestScriptPlayer> script;
    if (const char* s = arg_value("-script"))
        script = std::make_unique<game::TestScriptPlayer>(game::parse_test_script(s));
    // Mit Testskript feste Schritte von 1/60 s (wiederholbar), -realtime misst mit echter Zeit.
    const bool fixed_step = (script != nullptr || arg_flag("-fixed-step")) && !arg_flag("-realtime");

    Clock clock;
    double last = 0, game_time = 0;
    bool shot_done = false;
    FrameMeter meter;
    while (window.pump_messages()) {
        const double now = clock.seconds();
        double dt = (std::min)(0.1, now - last);
        const double frame_ms = (now - last) * 1000.0;
        last = now;
        if (fixed_step) dt = 1.0 / 60.0;
        game_time += dt;
        const double t_quit = fixed_step ? game_time : now;
        if (opt.quit_after > 0 && t_quit > opt.quit_after) break;
        view.width = renderer->width();
        view.height = renderer->height();

        std::vector<std::string> shots;
        bool quit = false;
        if (script) quit = control.play(script->due(int32_t(game_time * 1000.0)), shots);

        // Mit Testskript zählt keine Eingabe von Hand (wiederholbare Bilder), außer mit -script-input.
        const bool manual = !script || arg_flag("-script-input");
        control.mouse(window, manual, game_time, dt);
        control.keys(window, manual, dt, scene);
        display.handle_toggle(window, *renderer);

        // Spiel
        game.update(dt);
        const game::Hero& hero = game.hero();
        hero_model.set_motion(hero.gait != game::Gait::Stand ? run : stand);
        hero_model.pose(float(hero.clip_time));
        const double foot_x = game::units_to_px_x(hero.x, hero.y), foot_y = game::units_to_px_y(hero.x, hero.y);
        const double height = game.hero_height();
        if (control.follow) {
            view.cam_x = foot_x;
            // Bildmitte auf die Körpermitte (etwa 50 Modelleinheiten über dem Fuß).
            view.cam_y = foot_y - (height + 50.0) * game::kModelPixels * game::kViewCos;
        }
        double dir_a = 1, dir_b = 0;
        game::grid_dir_to_model(hero.dir_x, hero.dir_y, dir_a, dir_b);
        std::vector<scene::SceneObject> objects;
        if (show_hero) {
            scene::SceneObject o;
            o.cx = hero.cell_x();
            o.cy = hero.cell_y();
            o.draw = [&](Renderer& r) {
                hero_model.draw(r, view, foot_x, foot_y, height, dir_a, dir_b, lookup, pages);
            };
            objects.push_back(o);
        }

        // Bild
        const double t_shot = fixed_step ? game_time : now;
        const bool opt_shot = !opt.shot_path.empty() && !shot_done && t_shot >= opt.shot_at;
        if (opt_shot) shots.push_back(opt.shot_path);
        scene.pump(view);
        Image capture;
        if (renderer->begin_frame(0xff000000u)) {
            scene.render(view, game_time, objects);
            renderer->end_frame(shots.empty() ? nullptr : &capture);
        } else {
            sleep_ms(20);
            continue;
        }
        for (const std::string& path : shots) {
            if (capture.empty()) continue;
            save_bmp(path, capture);
            log_line("Bild gespeichert: %s (Zelle %d,%d Ebene %d, Zoom %.2f, %dx%d)", path.c_str(), hero.cell_x(),
                     hero.cell_y(), hero.floor, view.zoom, capture.width, capture.height);
        }
        if (opt_shot) {
            shot_done = true;
            if (opt.quit_after <= 0 && !script) break;
        }
        if (quit) break;

        if (meter.count(now, frame_ms, scene.stats())) {
            const scene::SceneStats& st = scene.stats();
            const scene::TexturePageStats& ps = pages.stats();
            log_line(
                "Bilder/s %.1f (mittel %.2f ms, längste %.1f ms), %dx%d Zoom %.2f, Zelle %d,%d Ebene %d, Sektoren %zu "
                "(%.1f MB, %llu sofort), Texturen %zu (%llu Seiten, %llu sofort, %llu ersetzt), beim Zeichnen "
                "nachgeladen %d, Sprites %d, Auflagen %d, Boden %d",
                meter.fps, meter.sum_ms / meter.frames, meter.worst, view.width, view.height, view.zoom, hero.cell_x(),
                hero.cell_y(), hero.floor, store.size(), store.bytes() / 1048576.0,
                static_cast<unsigned long long>(store.sync_loads()), ps.resident,
                static_cast<unsigned long long>(ps.page_textures), static_cast<unsigned long long>(ps.sync_decodes),
                static_cast<unsigned long long>(ps.evictions), meter.sync_total, st.sprites, st.floor_patches,
                st.ground_cells);
            char title[256];
            std::snprintf(title, sizeof(title),
                          "Sacred Gold (re-sacredgold): Spiel, %s, %.0f Bilder/s, Zelle %d,%d Ebene %d, Zoom %.2f",
                          renderer->name(), meter.fps, hero.cell_x(), hero.cell_y(), hero.floor, view.zoom);
            window.set_title(title);
            meter.restart(now);
        }
    }
    return 0;
}

}  // namespace

SACRED_PREVIEW("game",
               "Spiel: Welt über den Renderer mit dem Helden [-cell x,y] [-floor n] [-zoom z] [-script \"...\"], "
               "Linksklick läuft",
               preview_game);

}  // namespace sacred
