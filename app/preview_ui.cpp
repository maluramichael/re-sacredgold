// Prüfansicht Oberfläche (Meilenstein 10): "sacred.exe -preview menu [-screen main|hero|loading|options|credits|
// extras|multiplayer] [-uw] [-hover x,y] [-select <figur>] [-progress <0..1>] [-loading <0|1|2>] [-ini <datei>]
// [-mute] [-quit-dialog <1..8>]".
// Hauptmenü, Heldenwahl, Ladebildschirm, Optionen und Abspann der eigenen Engine (engine/ui), bedient mit
// Maus und Tastatur (Pfeile, Eingabe, Esc). Knöpfe führen zwischen den Bildschirmen, "Spiel starten" endet
// vorerst im Ladebildschirm. -uw zeigt die Bilder des Addons (wie das Original 2.28), sonst die des ersten
// Spiels. -hover setzt die Maus fest auf einen virtuellen Punkt von 1024x768 (für Bilder mit -shot),
// -select wählt eine Figur der Heldenwahl (0 = links). Einstellungen aus sacred.ini neben der Exe (oder -ini),
// die Kommandozeile (-res, -fullscreen, -exclusive, -vsync, -renderer) geht vor; OK im Optionsmenü schreibt
// die Datei und stellt die Anzeige ohne Neustart um.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <string>
#include <vector>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "audio/audio_device.h"
#include "audio/sound_bank.h"
#include "audio/stream.h"
#include "core/file.h"
#include "core/image.h"
#include "core/log.h"
#include "display.h"
#include "gamedata/gamedata.h"
#include "gfx/renderer.h"
#include "model/mdl.h"
#include "model/render.h"
#include "platform/clock.h"
#include "platform/window.h"
#include "preview.h"
#include "ui/font.h"
#include "ui/frontend.h"
#include "ui/frontend_assets.h"
#include "ui/settings.h"

namespace sacred {
namespace {

struct Keys {
    bool prev[256] = {};
    bool edge(const Window& w, int vk) {
        const bool now = w.key_down(vk);
        const bool e = now && !prev[vk & 0xff];
        prev[vk & 0xff] = now;
        return e;
    }
    // Flanke mit Tastenwiederholung beim Halten (nach 400 ms alle 50 ms), für Rücktaste und Entf im Namensfeld.
    unsigned long next_repeat[256] = {};
    bool repeat(const Window& w, int vk) {
        const unsigned long t = tick_ms();
        if (edge(w, vk)) {
            next_repeat[vk & 0xff] = t + 400;
            return true;
        }
        if (w.key_down(vk) && long(t - next_repeat[vk & 0xff]) >= 0) {
            next_repeat[vk & 0xff] = t + 50;
            return true;
        }
        return false;
    }
};

int preview_menu(const Options& opt, const Vfs& vfs) {
    const std::string ini = arg_value("-ini") ? arg_value("-ini") : default_settings_path();
    UiSettings settings;
    const bool have_ini = settings_file_allowed() && load_settings(ini, &settings);
    log_line("Menü: Einstellungen %s (%s)", ini.c_str(), have_ini ? "gelesen" : "Vorgabe");

    DisplayControl display(opt);
    DisplaySettings ds = display.initial();
    if (!arg_value("-res")) {
        ds.width = settings.width;
        ds.height = settings.height;
    }
    if (!arg_flag("-fullscreen") && !arg_flag("-exclusive")) ds.mode = settings.mode;
    if (!arg_value("-vsync")) ds.vsync = settings.vsync;
    display.set_initial(ds);
    if (!arg_value("-renderer")) display.set_kind(parse_renderer_kind(settings.renderer.c_str()));
    settings.width = ds.width;
    settings.height = ds.height;
    settings.mode = ds.mode;
    settings.vsync = ds.vsync;

    Window window("Sacred Gold (re-sacredgold): Menü", ds.width, ds.height);
    window.set_escape_closes(false);
    std::unique_ptr<Renderer> r = display.open(window);

    // Daten: Texturen, Schriften, Texte und Heldenvorlagen, Modelle.
    TextureArchive tex(vfs.require("PAK/texture.pak"));
    std::unique_ptr<TextureArchive> tex03;
    if (!vfs.find("PAK/texture03.pak").empty()) tex03 = std::make_unique<TextureArchive>(vfs.find("PAK/texture03.pak"));
    FontLibrary fonts_lib;
    for (FontFace f : {FontFace::Antiqua, FontFace::Carolingia}) {
        const std::string path = vfs.find(font_face_file(f));
        if (path.empty() || !fonts_lib.add(path)) log_line("Menü: Schrift %s nicht geladen", font_face_file(f));
    }
    GameData gd = GameData::load(vfs);
    ModelPak models(vfs.require("PAK/models.pak"));
    TextureLookup lookup;
    lookup.add_archive(&tex);
    if (tex03) lookup.add_archive(tex03.get());
    FrontendData data;
    data.texts = &gd.texts;
    data.heroes = &gd.heroes;
    const std::string credits = vfs.find("credits2.txt");
    if (!credits.empty()) {
        const std::vector<uint8_t> c = read_file(credits);
        data.credits.assign(c.begin(), c.end());
    }

    FontCache fonts;
    FrontendAssets assets(vfs, *r, tex);
    assets.enable_figures(&models, &lookup, &gd.items);
    const Look look = arg_flag("-uw") ? Look::Underworld : Look::Sacred;
    Frontend fe(look, fonts, data);
    fe.set_assets(&assets);
    fe.set_settings(settings);
    fe.set_original_mode(arg_flag("-original"));

    Screen start = Screen::Main;
    if (const char* s = arg_value("-screen")) {
        if (!parse_screen(s, &start)) log_line("Menü: unbekannter Bildschirm \"%s\"", s);
    }
    if (start == Screen::Hero)
        fe.open_hero(look == Look::Underworld, true);
    else
        fe.open(start);
    if (const char* sel = arg_value("-select")) fe.choose_hero(std::atoi(sel));
    if (const char* q = arg_value("-quit-dialog")) fe.open_quit_dialog(std::atoi(q));
    const char* fixed_progress = arg_value("-progress");
    if (fixed_progress) fe.set_loading_progress(float(std::atof(fixed_progress)));
    if (const char* li = arg_value("-loading")) fe.set_loading_image(std::atoi(li));
    float hover_x = -1, hover_y = -1;
    if (const char* h = arg_value("-hover")) std::sscanf(h, "%f,%f", &hover_x, &hover_y);

    // Ton.
    std::unique_ptr<AudioDevice> dev;
    std::unique_ptr<SoundBank> bank;
    if (!arg_flag("-mute")) {
        try {
            bank = std::make_unique<SoundBank>(vfs);
            dev = std::make_unique<AudioDevice>(window.handle());
        } catch (const std::exception& e) {
            log_line("Menü: Ton aus: %s", e.what());
            dev.reset();
        }
    }
    SoundHandle music = 0, voice = 0;
    float music_volume = float(settings.music_volume) / 100.0f;

    Clock clock;
    Keys keys;
    double last = 0;
    bool shot_done = false;
    bool prev_mouse = false;
    while (window.pump_messages()) {
        const double now = clock.seconds();
        if (opt.quit_after > 0 && now > opt.quit_after) break;
        display.handle_toggle(window, *r);
        UiInput in;
        in.dt = (std::min)(0.1, now - last);
        last = now;
        const bool mouse = window.mouse_left();
        in.mouse_down = mouse;
        in.mouse_pressed = mouse && !prev_mouse;
        in.mouse_released = !mouse && prev_mouse;
        prev_mouse = mouse;
        if (hover_x >= 0) {
            const RectF p = fe.ui_scale(r->width(), r->height()).place(RectF{hover_x, hover_y, 0, 0});
            in.mouse_x = p.x;
            in.mouse_y = p.y;
        } else if (window.mouse_seen()) {
            // Fensterpixel auf Bildspeicherpixel (gleich groß außer bei Größenwechseln).
            in.mouse_x = pointer_in_picture(window.mouse_x(), window.width(), r->width());
            in.mouse_y = pointer_in_picture(window.mouse_y(), window.height(), r->height());
        }
        in.key_up = keys.edge(window, VK_UP);
        in.key_down = keys.edge(window, VK_DOWN);
        in.key_left = keys.edge(window, VK_LEFT);
        in.key_right = keys.edge(window, VK_RIGHT);
        in.key_enter = keys.edge(window, VK_RETURN);
        in.key_escape = keys.edge(window, VK_ESCAPE);
        in.typed = window.take_typed();
        in.key_backspace = keys.repeat(window, VK_BACK);
        in.key_delete = keys.repeat(window, VK_DELETE);
        if (fe.screen() == Screen::Loading && !fixed_progress)
            fe.set_loading_progress((std::min)(1.0f, fe.loading_progress() + float(in.dt) / 3.0f));
        {
            char info[160];
            std::snprintf(info, sizeof(info), "%s, %s %dx%d, VSync %s", r->name(), window_mode_name(r->display().mode),
                          r->width(), r->height(), r->display().vsync ? "an" : "aus");
            fe.set_display_info(info);
        }

        if (!r->begin_frame(0xff000000u)) {
            sleep_ms(20);
            continue;
        }
        fe.frame(r.get(), r->width(), r->height(), in);
        const bool want_shot = !opt.shot_path.empty() && !shot_done && now >= opt.shot_at;
        Image shot;
        r->end_frame(want_shot ? &shot : nullptr);
        if (want_shot) {
            if (shot.empty())
                log_line("Menü: Bild ließ sich nicht auslesen");
            else
                save_bmp(opt.shot_path, shot);
            log_line("Bild gespeichert: %s (%dx%d, %s, %s)", opt.shot_path.c_str(), shot.width, shot.height, r->name(),
                     screen_name(fe.screen()));
            shot_done = true;
            if (opt.quit_after <= 0) break;
        }

        bool quit = false;
        for (const FrontendEvent& e : fe.take_events()) {
            switch (e.kind) {
                case FrontendEvent::Kind::Quit:
                    quit = true;
                    break;
                case FrontendEvent::Kind::PlayMusic:
                    if (dev && bank) {
                        dev->mixer().stop(music);
                        std::shared_ptr<PcmStream> s = bank->open_music(e.name);
                        music = s ? dev->play_stream(s, music_volume, true) : 0;
                        log_line("Menü: Musik %s", e.name.c_str());
                    }
                    break;
                case FrontendEvent::Kind::MusicVolume:
                    music_volume = e.value;
                    if (dev) dev->mixer().set_volume(music, music_volume);
                    break;
                case FrontendEvent::Kind::PlaySound:
                    if (dev && bank) {
                        const SoundHandle h = dev->play(bank->clip(e.id), 0.8f, false, e.pan);
                        if (e.name == "voice") voice = h;
                    }
                    break;
                case FrontendEvent::Kind::StopVoice:
                    if (dev) dev->mixer().stop(voice);
                    voice = 0;
                    break;
                case FrontendEvent::Kind::ApplySettings: {
                    const bool ok = display.apply(*r, e.settings.display());
                    const bool saved = settings_file_allowed() && save_settings(ini, e.settings);
                    log_line("Menü: Einstellungen übernommen (%s), %s %s",
                             ok ? "Anzeige umgestellt" : "Anzeige abgelehnt",
                             saved ? "gespeichert in" : "nicht gespeichert:", ini.c_str());
                    break;
                }
                case FrontendEvent::Kind::StartGame:
                    log_line("Menü: Spiel starten, Klasse %u, Schwierigkeit %d, Name %s", e.hero_class, e.difficulty,
                             e.name.c_str());
                    break;
            }
        }
        if (quit) break;
        sleep_ms(1);
    }
    return 0;
}

}  // namespace

SACRED_PREVIEW("menu",
               "Menüs: Hauptmenü, Heldenwahl, Laden, Optionen [-screen main|hero|loading|options|credits] [-uw] "
               "[-hover x,y] [-select n] [-progress f] [-ini datei] [-mute]",
               preview_menu);

}  // namespace sacred
