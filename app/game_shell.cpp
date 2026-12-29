// Spielsitzung von sacred.exe (Paket flow, docs/module-flow.md): führt den Zustandsautomaten flow::SessionFlow aus
// und verbindet ihn mit Fenster, Renderer, Filmen (engine/video), Menüs (engine/ui), Ton (engine/audio), der
// Spielsitzung (engine/game) und ihrer Darstellung (engine/scene). Mit -script steuert ein Testskript Maus,
// Tasten und Bildaufnahmen (engine/flow/script.h), die Zeit läuft dann in festen Schritten von 1/60 s.
// Bauweise nach re-silver engine/game/shell_flow (eigenes Projekt): die Maschine stellt Aufträge, die Ansicht
// führt sie aus.
#include "game_shell.h"

#include "platform/args.h"
#include "platform/clock.h"
#include "platform/os.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "achievement_play.h"
#include "app.h"
#include "assets/texture.h"
#include "assets/vfs.h"
#include "audio/audio_device.h"
#include "audio/sound_bank.h"
#include "audio/sound_names.h"
#include "autopilot_host.h"
#include "autosave_play.h"
#include "combat_view.h"
#include "core/background.h"
#include "core/file.h"
#include "core/image.h"
#include "core/log.h"
#include "core/performance_display.h"
#include "display.h"
#include "flow/cheat_actions.h"
#include "flow/cheats.h"
#include "flow/flow.h"
#include "flow/script.h"
#include "flow/showcase.h"
#include "flow/soundtrack.h"
#include "flow/teleport.h"
#include "game/arts.h"
#include "game/hero_character.h"
#include "game/horses.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "gamedata/hero_save.h"
#include "gfx/renderer.h"
#include "ground_tip.h"
#include "hud/hero_item_sink.h"
#include "hud/horse_window.h"
#include "hud/hud.h"
#include "hud/hud_images.h"
#include "hud/item_pictures.h"
#include "hud/map_screens.h"
#include "hud/master_window.h"
#include "hud/quest_book.h"
#include "hud/smith_window.h"
#include "hud/trade_screen.h"
#include "interact/interaction.h"
#include "interact_view.h"
#include "model/mdl.h"
#include "model/render.h"
#include "mods/mod_scripts.h"
#include "net_play.h"
#include "platform/window.h"
#include "portal_view.h"
#include "record_play.h"
#include "rules/item_compare.h"
#include "rules/item_rules.h"
#include "save_play.h"
#include "scene/actor_models.h"
#include "scene/actor_scene.h"
#include "scene/art_fx.h"
#include "scene/forge_fx.h"
#include "scene/gun_fx.h"
#include "scene/particles.h"
#include "scene/streamer.h"
#include "scene/texture_pages.h"
#include "scene/weather_view.h"
#include "scene/world_scene.h"
#include "shared_chest_play.h"
#include "ui/font.h"
#include "ui/frontend.h"
#include "ui/frontend_assets.h"
#include "ui/internal_menu.h"
#include "ui/key_names.h"
#include "ui/settings.h"
#include "ui/widgets.h"
#include "video/movie_player.h"
#include "video/movie_screen.h"
#include "video/movie_table.h"
#include "walk_trace.h"
#include "world/world.h"

namespace sacred {
namespace {

using flow::FlowRequest;
using flow::State;

// What the caches of a session may take: a 32 bit process has 2 GB for everything.
constexpr size_t kTextureCacheBytes = 32u << 20;
constexpr size_t kItemPictureBytes = 24u << 20;

struct KeyEdges {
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

// Esc-Menü im Spiel: eigene Gestaltung mit den Bausteinen des Originals (Rahmen, Knöpfe); das Esc-Menü des
// Originals ist nicht gelesen, die Wörter sind eigene.

// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding): Felder nach Besitz geordnet (Abbau rückwärts), ein Stück.
class GameShell {
public:
    GameShell(const Options& opt, const Vfs& vfs) : opt_(opt), vfs_(vfs) {}
    int run();

private:
    // Aufbau
    void open_window();
    void open_frontend();
    void open_audio();
    // Zustände
    void frame_movie();
    void frame_menu(const UiInput& in);
    void handle_frontend_events();
    void teleport(const game::CellPos& c);
    void init_menu();
    void read_menu_key_arg();
    void apply_menu_settings(const UiSettings& changed);
    void apply_menu_command(const MenuCommand& c);
    // Internal menu (main menu and game): the menu key, tab keys and the wheel of this frame.
    MenuKeys menu_input(bool may_open, bool keys, int wheel);
    bool menu_key(bool keys, MenuKeys& out);  // true: the menu key was pressed in this frame
    void toggle_menu();
    void load_menu_places();
    // Over the main menu: fills to_frontend, which holds nothing but the pointer while the menu is open.
    MenuKeys main_menu_keys(const UiInput& in, UiInput& to_frontend);
    void draw_menu(Ui& ui, const UiInput& in, const MenuKeys& keys);
    // A minimized window draws no frame: the open menu still takes its keys.
    void menu_without_frame(const UiInput& in, const MenuKeys& keys);
    // Teleporter tab: a jump in a running game, or through a new one; arrive_jump does the landing.
    void jump(const MenuCommand& c);
    void arrive_jump(const MenuCommand& c);
    void refresh_saves();
    void handle_save_event(const FrontendEvent& e);
    int esc_sub_ = 0;        // Menü im Spiel: 0 das Menü, 1 Optionen, 2 Fenster der Spielstände
    SavePlay saves_;         // Spielstände (save_play.h)
    AutosavePlay autosave_;  // Auto-Save der Engine (autosave_play.h), nie im Original-Modus
    void autosave_frame(double dt, const flow::FoeSurvey& foes);
    AchievementPlay achievements_;  // Erfolge (achievement_play.h), nie im Original-Modus
    void achievements_frame(double dt);
    // Tastenbelegung (ui/key_binds.h): im Original-Modus immer die Vorgaben.
    KeyBinds keys_now() const { return original_ ? KeyBinds() : settings_.keys; }
    bool bound(KeyAction a) {
        return key_active(keys_now(), a, settings_.menu_key, [this](int vk) { return keys_.edge(*window_, vk); });
    }
    void start_events();
    void begin_load(int slot);
    bool load_from_game_ = false;  // der laufende Ladevorgang eines Spielstands kam aus dem Spiel, nicht aus dem Menü
    void frame_loading();
    void frame_startup();
    void frame_game(const UiInput& in, double dt);
    void handle_requests();
    void start_movies(const std::vector<int>& cues);
    void leave_game();
    bool loading_step();
    void apply_start_teleport();
    void apply_start_wear();
    bool locate(const flow::ScriptStep& s, float& x, float& y);
    void save_shots(const Image& capture);
    void open_performance_display();
    void apply_performance_settings();
    void performance_key();  // Ctrl+F11
    void log_fps(double now, double frame_ms);

    const Options& opt_;
    const Vfs& vfs_;
    std::unique_ptr<Window> window_;
    DisplayControl* display_ = nullptr;
    std::unique_ptr<DisplayControl> display_owner_;
    re::perf::Display perf_;  // frames per second and latency over the shown picture (Ctrl+F11)
    bool perf_key_was_down_ = false;
    std::unique_ptr<Renderer> r_;
    std::string ini_;
    UiSettings settings_;

    // Menü
    std::unique_ptr<TextureArchive> tex_, tex03_;
    std::unique_ptr<FontLibrary> font_lib_;
    std::unique_ptr<GameData> gd_;
    std::unique_ptr<ModelPak> models_;
    std::unique_ptr<TextureLookup> lookup_;
    std::unique_ptr<FontCache> fonts_;
    std::unique_ptr<FrontendAssets> assets_;
    int startup_step_ = 0;  // Ladebild des Programmstarts (frame_startup)
    std::unique_ptr<Frontend> fe_;
    std::unique_ptr<Ui> game_ui_;
    FrontendData fe_data_;
    std::vector<HeroSave> hero_saves_;
    // Spieloberfläche (engine/hud): Leiste, Inventar, Statistik, Mauszeiger.
    std::unique_ptr<hud::HudImages> hud_images_;
    std::unique_ptr<hud::ItemPictures> item_pictures_;
    hud::Hud hud_;
    hud::TradeScreen trade_;      // Händlerfenster
    hud::SmithWindow smith_;      // Schmiedefenster
    hud::MasterWindow master_;    // the combat master's window
    SharedChestPlay chest_play_;  // gemeinsame Truhe aller Helden (Karte 3349, nie im Original-Modus)
    bool other_window_open() const;
    hud::HorseWindow horse_;  // Pferdefenster
    hud::QuestBookWindow book_;
    hud::MapScreens maps_;  // Weltkarte und Übersichtskarte
    bool prev_right_ = false, press_on_ui_ = false, game_cursor_ = false;
    void set_game_cursor(bool on);

    // Ton: alles, was klingt, geht durch soundtrack_ (flow/soundtrack.h); Sprünge meldet handle_requests.
    std::unique_ptr<AudioDevice> dev_;
    std::unique_ptr<Recorder> rec_;  // -showcase-record
    bool rec_due_ = false;           // dieser Logikschritt ist ein Videobild
    uint64_t video_steps_ = 0;       // Autopilot: Logikschritte im Video (ohne Filme, Rast gekürzt), Länge in 1x
    std::unique_ptr<SoundBank> bank_;
    std::unique_ptr<flow::SoundOutput> output_;
    flow::Soundtrack soundtrack_;
    SoundHandle voice_ = 0;
    SoundHandle script_voice_ = 0;  // Zeile von PlaySound: eine zur Zeit (0x693FE0)
    bool script_talk_ = false;      // Dialogfenster offen im letzten Bild
    float cinema_bars_ = 0;         // Höhe der Kinobalken bei 768 Bildzeilen

    // Filme
    std::unique_ptr<MovieScreen> movie_;
    std::deque<std::string> movie_queue_;
    bool original_ = false;                                    // Original-Modus (docs/plan.md)
    FilmPlacement film_placement_ = FilmPlacement::Stretched;  // COMPAT_VIDEO of the Settings.cfg
    std::unique_ptr<ModScripts> mod_scripts_;  // Lua-Skripte der aktiven Mods, je Sitzung (nicht im Original-Modus)
    Cheats cheats_;
    InternalMenu menu_;                // internes Menü (HANDBUCH 37, #3795): Taste menu_key, Standard F10
    std::optional<MenuCommand> jump_;  // Teleporter: waits for the new game to load
    bool jumped_ = false;              // this session was reached by a jump: no saves of its own
    bool menu_test_ = false;           // SACRED_MENU_TEST: a test opens the menu in background mode
    int turbo_ = 1;                    // -turbo N: gezeichnet wird jedes N-te Spielbild
    uint32_t turbo_frame_ = 0;
    bool draw_ = true;
    uint32_t drawn_frames_ = 0;  // headless: which drawn frames get pixels
    bool extras_movie_ = false;  // Film im Menü Extras gewählt: spielt immer, auch bei "Intro-Filme überspringen"

    // Welt (bleibt über Sitzungen) und Sitzung
    std::unique_ptr<WorldData> world_;
    std::unique_ptr<scene::TexturePages> pages_;
    std::unique_ptr<scene::Streamer> streamer_;
    std::unique_ptr<scene::ActorModels> actor_models_;
    std::unique_ptr<game::GameSession> session_;
    std::unique_ptr<scene::WorldScene> scene_;
    std::unique_ptr<scene::ActorScene> actors_;
    // Wetter und Partikel der Skripte (#3713): Zustand, Darstellung, laufende Systeme, Ton des Regens.
    game::Weather weather_;
    std::unique_ptr<scene::WeatherView> weather_view_;
    scene::Particles particles_;
    scene::ArtEffects art_fx_;  // Wirkungen der Künste und Zauber als Teilchen (scene/art_fx.h)
    scene::ForgeFx forge_fx_;   // the forge ritual of quest 72 and 73 (scene/forge_fx.h)
    scene::GunFx gun_fx_;       // the fires of the Dwarf's gun arts (scene/gun_fx.h)
    SoundHandle rain_voice_ = 0;
    double weather_dt_ = 0;              // Zeit der Logik seit dem letzten gezeichneten Bild (Schneeflocken)
    const char* weather_arg_ = nullptr;  // -weather rain|fog|snow|none[:Stärke]
    void set_weather(const std::string& kind, int value);  // -weather und der Skriptbefehl weather
    // Paket interact: Klicks auf Kreaturen und Objekte, Dialoge, Auslöser, Behälter (docs/module-interact.md).
    std::unique_ptr<interact::Interaction> interact_;
    std::unique_ptr<hud::HeroItemSink> item_sink_;  // Ablage der Interaktion im Inventar des Helden
    InteractView interact_view_;
    // Gegenstandsvergleich im Tooltip (Karte 3346): Einstellung compare_tooltip, nie im Original-Modus; Sprache der
    // Überschrift wie die des internen Menüs. apply_tip_compare gibt es in jedem Bild an die Fenster weiter.
    hud::TipCompare tip_compare_;
    hud::TipLanguage tip_language_ = hud::TipLanguage::English;
    void apply_tip_compare();
    // Lootfilter der Schilder am Boden (Karte 3348): Einstellungen loot_*, nie im Original-Modus, gehaltene Taste
    // loot_key zeigt alle Namen; gilt nur für die eigene Anzeige (auch im Mehrspieler). -loot-filter off|dim|hide für
    // diesen Lauf.
    void apply_loot_filter();
    void read_loot_arg();
    PortalView portal_view_;  // Wegpunkte: Tore und Auswahlliste
    game::OriginalCamera original_camera_;
    CombatView combat_view_;     // Kampf: Klick auf Gegner, Töne, Schadenszahlen (docs/module-combat.md)
    bool attack_press_ = false;  // der laufende Druck hat einen Angriff begonnen (gehalten: weiter zuschlagen)
    InteractHover hover_;
    int load_phase_ = 0;
    game::View view_;
    double zoom_base_ = 1;
    bool follow_ = true;
    // Zeit des Bildes seit dem Laden (Wasser, Haltedauer) und Alter für den Modell-Cache: beide wachsen mit demselben
    // dt wie die Logik; cache_time_ läuft über Sitzungen weiter, weil die Modelle (actor_models_) sie überleben.
    double game_time_ = 0, cache_time_ = 0;
    bool prev_left_ = false;
    double press_time_ = -1, reorder_ = 0;
    bool shift_ = false;       // Umschalt in diesem Bild: der Held geht
    bool ctrl_ = false;        // Strg in diesem Bild: Klick schlägt von der Stelle
    bool walk_press_ = false;  // der laufende Druck hat einen Gang in die Welt befohlen
    WalkTrace trace_;          // Testskript-Befehl trace
    int64_t trace_ms_ = 0;

    // Mehrspieler (Paket net, app/net_play.h)
    std::unique_ptr<NetPlay> net_;
    double now_ = 0;  // Wanduhr der Hauptschleife (das Netz läuft immer in echter Zeit)
    void start_multiplayer(const game::HeroChoice& h, const MultiplayerChoice& c);

    flow::SessionFlow flow_;
    // Autopilot und Schaufenster (app/autopilot_host.h): seine Eingaben stehen in sf_ wie die eines Testskripts.
    AutopilotOptions auto_;
    std::unique_ptr<AutopilotHost> pilot_;
    double done_at_ = -1;        // Schaufenster: seit wann der Lauf zu Ende ist
    flow::ShowcaseTempo tempo_;  // Schaufenster: Warten und Zeichnen (flow/showcase.h)
    void open_autopilot();
    // Ohne Gerät (Bildschirmschoner, Sperrbild, minimiert) fällt das Bild aus, die Fenster werten ihre Klicks aber
    // beim Zeichnen aus: der Autopilot läuft trotzdem durch, Zeichenaufrufe außerhalb eines Bildes tun nichts.
    bool begin_ui_frame() { return r_->begin_frame(0xff000000u) || auto_.on; }
    bool manual() const { return !pilot_ && (!script_ || script_input_); }  // Maus und Tasten des Fensters gelten
    // Teleportersteine (#3748): die Liste der Hauptwelt ist offen und die Einstellung waypoint_map wählt die Karte.
    bool stone_map_wanted() const {
        return !original_ && settings_.waypoint_map && interact_ && interact_->portal_menu().open &&
               !interact_->portal_menu().underworld;
    }
    void draw_overlay(const UiInput& in);
    std::unique_ptr<flow::ScriptPlayer> script_;
    bool script_input_ = false;
    std::vector<std::string> shots_;
    bool quit_ = false;
    KeyEdges keys_;
    bool prev_mouse_ = false;
    flow::ScriptFrame sf_;
    const char* start_tp_ = nullptr;    // -tp CX,CY[,E]: einmal nach dem ersten Laden
    const char* start_wear_ = nullptr;  // -wear TYP,TYP,...: einmal nach dem ersten Laden anlegen
    bool gold_given_ = false;           // -gold N: einmal
    // Uhrzeit der neuen Uhr in Minuten. -daytime HH:MM verstellt nur, was zu sehen und zu hören ist (Leiste, Weltfarbe,
    // Musik), nicht die Spielzeit; für Bilder und zum Ausprobieren.
    int day_start_ = game::kNewClockMinutes;

    // Messung
    int frames_ = 0, total_frames_ = 0;
    double window_start_ = 0, worst_ = 0, sum_ms_ = 0;
    double t_update_ = 0, t_collect_ = 0, t_render_ = 0, t_present_ = 0;  // ms je Messfenster
};

void GameShell::open_window() {
    ini_ = arg_value("-ini") ? arg_value("-ini") : default_settings_path();
    // Autopilot und Schaufenster lesen und schreiben keine sacred.ini: immer die Vorgaben.
    const bool have_ini = !auto_.on && load_settings(ini_, &settings_);
    log_line("Sitzung: Einstellungen %s (%s)", ini_.c_str(), have_ini ? "gelesen" : "Vorgabe");
    display_owner_ = std::make_unique<DisplayControl>(opt_);
    display_ = display_owner_.get();
    // Original-Modus (-original oder Einstellung original_mode): 1024x768 wie das Original, keine eigenen Ergänzungen
    // (docs/plan.md "Original-Modus"); die gespeicherte Auflösung bleibt unverändert in der Datei.
    // Dieselbe Entscheidung wie beim Anlegen des Vfs (main.cpp): im Original-Modus sind keine Mods geladen.
    original_ = auto_.on || arg_flag("-original") || settings_.original_mode;
    if (original_ != vfs_.original_mode())
        log_line("Original-Modus: Sitzung %d, Vfs %d (Mods: %zu)", int(original_), int(vfs_.original_mode()),
                 vfs_.mods().mods().size());
    // Im Original-Modus keine Cheats. Der Autopilot läuft zwar im Original-Modus, nimmt sie aber, wenn man sie ihm
    // ausdrücklich mitgibt (Erkundungslauf, kein Beweislauf).
    if (auto_.on || !original_) {
        cheats_ = parse_cheats(arg_flag("-cheat-kill"), arg_flag("-cheat-god"), arg_value("-cheat-speed"));
        cheats_.arts = arg_flag("-cheat-arts");
        if (cheats_.any())
            log_line("Cheats: töten %d, unverwundbar %d, Tempo %.1f%s", int(cheats_.kill), int(cheats_.god),
                     cheats_.speed, auto_.on ? " (kein Beweislauf)" : "");
    }
    read_menu_key_arg();
    read_loot_arg();
    const int user_w = settings_.width, user_h = settings_.height;
    DisplaySettings ds = display_->initial();
    if (!arg_value("-res")) {
        ds.width = original_ ? 1024 : settings_.width;
        ds.height = original_ ? 768 : settings_.height;
    }
    if (!arg_flag("-fullscreen") && !arg_flag("-exclusive")) ds.mode = settings_.mode;
    if (!arg_value("-vsync")) ds.vsync = settings_.vsync;
    if (auto_.on) {
        // Immer Fenster ohne VSync; kopflos in 1024x768 wie das Original, im Schaufenster so groß wie die Kachel.
        ds.mode = WindowMode::Windowed;
        ds.width = 1024;
        ds.height = 768;
        ds.vsync = false;
        if (!auto_.record.empty()) ds.width = 1920, ds.height = 1080;
    }
    const char* title = "Sacred Gold (re-sacredgold)";
    if (auto_.tiled) {
        window_ = std::make_unique<Window>(title, ds.width, ds.height, true, &auto_.tile);
        ds.width = window_->width();
        ds.height = window_->height();
    }
    display_->set_initial(ds);
    if (!arg_value("-renderer")) display_->set_kind(parse_renderer_kind(settings_.renderer.c_str()));
    settings_.width = original_ ? user_w : ds.width;
    settings_.height = original_ ? user_h : ds.height;
    settings_.mode = ds.mode;
    settings_.vsync = ds.vsync;
    if (!window_) window_ = std::make_unique<Window>(title, ds.width, ds.height);
    window_->set_escape_closes(false);
    r_ = display_->open(*window_);
}

void GameShell::open_frontend() {
    // Spielstände des Originals: Save im Spielordner (cEngine::save schreibt .\Save), für Läufe auch ein anderer.
    const char* originals = arg_value("-original-saves");
    saves_.set_original_dir(originals ? originals : path_join(vfs_.game_dir(), "Save"));
    saves_.set_export(settings_.export_original_saves);
    tex_ = std::make_unique<TextureArchive>(vfs_.require("PAK/texture.pak"));
    if (!vfs_.find("PAK/texture03.pak").empty())
        tex03_ = std::make_unique<TextureArchive>(vfs_.find("PAK/texture03.pak"));
    font_lib_ = std::make_unique<FontLibrary>();
    for (FontFace f : {FontFace::Antiqua, FontFace::Carolingia}) {
        const std::string path = vfs_.find(font_face_file(f));
        if (path.empty() || !font_lib_->add(path)) log_line("Sitzung: Schrift %s nicht geladen", font_face_file(f));
    }
    gd_ = std::make_unique<GameData>(GameData::load(vfs_));
    models_ = std::make_unique<ModelPak>(vfs_.require("PAK/models.pak"));
    lookup_ = std::make_unique<TextureLookup>();
    lookup_->add_archive(tex_.get());
    if (tex03_) lookup_->add_archive(tex03_.get());
    fe_data_.texts = &gd_->texts;
    fe_data_.heroes = &gd_->heroes;
    hero_saves_ = load_hero_saves(hero_save_dir(vfs_.game_dir()));  // Charakterliste des Unterwelt-Feldzugs
    log_line("Sitzung: %zu Heldendateien", hero_saves_.size());
    fe_data_.hero_saves = &hero_saves_;
    fe_data_.weapons = &gd_->weapons;
    fe_data_.items = &gd_->items;
    // Ohne Settings.cfg bleibt die Zeile: die GOG-Fassung 2.28 liefert VIOLENCE : 0 mit.
    const std::string cfg = vfs_.find("Settings.cfg");
    if (!cfg.empty()) {
        const std::vector<uint8_t> c = read_file(cfg);
        const std::string text(c.begin(), c.end());
        fe_data_.violence_row = original_shows_violence(text);
        if (!original_compat_video(text)) film_placement_ = FilmPlacement::Shifted;
    }
    const std::string credits = vfs_.find("credits2.txt");
    if (!credits.empty()) {
        const std::vector<uint8_t> c = read_file(credits);
        fe_data_.credits.assign(c.begin(), c.end());
    }
    fonts_ = std::make_unique<FontCache>();
    assets_ = std::make_unique<FrontendAssets>(vfs_, *r_, *tex_);
    assets_->enable_figures(models_.get(), lookup_.get(), &gd_->items);
    // Das Original 2.28 zeigt die Bilder des Addons (docs/module-ui.md); -look sacred die des ersten Spiels.
    const char* look = arg_value("-look");
    const Look l = (look && std::string(look) == "sacred") ? Look::Sacred : Look::Underworld;
    fe_ = std::make_unique<Frontend>(l, *fonts_, fe_data_);
    fe_->set_assets(assets_.get());
    fe_->set_settings(settings_);
    fe_->set_original_mode(original_);
    game_ui_ = std::make_unique<Ui>(*fonts_);
    game_ui_->set_images(&assets_->images());
    hud_images_ = std::make_unique<hud::HudImages>();
    hud_images_->load(*tex_, *r_);
    item_pictures_ = std::make_unique<hud::ItemPictures>(*models_, *lookup_, *gd_);
    hud_.set_images(hud_images_.get());
    interact_view_.set_images(hud_images_.get());
    hud_.set_pictures(item_pictures_.get());
    trade_.window().set_images(hud_images_.get());
    trade_.window().set_pictures(item_pictures_.get());
    smith_.set_images(hud_images_.get());
    smith_.set_pictures(item_pictures_.get());
    master_.set_images(hud_images_.get());
    master_.set_pictures(item_pictures_.get());
    chest_play_.window().set_images(hud_images_.get());
    chest_play_.window().set_pictures(item_pictures_.get());
    horse_.set_images(hud_images_.get());
    book_.set_images(hud_images_.get());
    book_.set_pictures(item_pictures_.get());
    maps_.set_assets(hud_images_.get(), tex_.get());
    soundtrack_.set_music_volume(float(settings_.music_volume) / 100.0f);
    soundtrack_.set_effects_volume(float(settings_.opt.sfx_volume) / 128.0f);  // Regler / 128 wie beim Start (0x817230)
}

void GameShell::set_game_cursor(bool on) {
    // Im Spiel zeichnet die Oberfläche den Zeiger des Originals (MOUSE_MAIN, OpenSacred docs/re/cursor.md); der
    // Zeiger von Windows wird über der Zeichenfläche ausgeblendet (Klassenzeiger leer, WM_SETCURSOR setzt dann keinen).
    if (on == game_cursor_ || !window_) return;
    game_cursor_ = on;
    window_->set_system_cursor_hidden(on);
}

void GameShell::open_audio() {
    if (arg_flag("-mute") || (auto_.on && !auto_.sound)) return;
    if (arg_flag("-showcase-nomusic")) {
        soundtrack_.mute_music();
        log_line("Ton: ohne Musik (-showcase-nomusic)");
    }
    try {
        bank_ = std::make_unique<SoundBank>(vfs_);
        // Im Hintergrundmodus stumm (core/background.h); bei der Aufnahme holt sie den Ton selbst ab.
        dev_ = std::make_unique<AudioDevice>(window_->handle(), Mixer::kDefaultRate, false, rec_ != nullptr);
        output_ = flow::device_output(*dev_, *bank_);
        soundtrack_.set_output(output_.get());
    } catch (const std::exception& e) {
        log_line("Sitzung: Ton aus: %s", e.what());
        dev_.reset();
    }
}

void GameShell::start_movies(const std::vector<int>& cues) {
    movie_queue_.clear();
    std::string why;
    const bool playable = movies_available(&why);
    if (!playable) log_line("Filme übersprungen: nicht abspielbar (%s)", why.c_str());
    // "Intro-Filme überspringen": -skipintro oder die Einstellung (Vorgabe an); im Original-Modus (-original) laufen
    // die Filme wie im Original, nur -skipintro schaltet es dort ein. Filme aus dem Menü Extras spielen immer.
    const bool skip = arg_flag("-skipintro") || (settings_.skip_intro && !original_);
    const std::vector<int> played = skip && !extras_movie_ ? without_intro_cues(cues) : cues;
    if (played.size() != cues.size()) log_line("Intro-Filme übersprungen (Einstellung oder -skipintro)");
    extras_movie_ = false;
    for (int cue : played) {
        if (!playable) break;
        for (const std::string& p :
             movie_paths(static_cast<MovieCue>(cue), [&](const std::string& rel) { return vfs_.find(rel); }))
            movie_queue_.push_back(p);
    }
    movie_.reset();
    if (movie_queue_.empty()) {
        flow_.movies_finished();
        if (flow_.state() == State::Menu) fe_->request_music();  // Film der Extras ließ sich nicht spielen
    }
}

void GameShell::frame_movie() {
    // Nächsten Film starten; nicht abspielbare überspringen.
    while (!movie_ && !movie_queue_.empty()) {
        const std::string p = movie_queue_.front();
        movie_queue_.pop_front();
        movie_ = std::make_unique<MovieScreen>(*r_, *window_);
        movie_->set_enter_skips(!original_);
        movie_->set_placement(film_placement_);
        movie_->set_input(!pilot_);
        std::string err;
        // Silent too while recording (DirectShow would play past the recording to the sound card) and without music
        // (the films carry it in their sound).
        const bool silent = rec_ || arg_flag("-mute") || arg_flag("-showcase-nomusic") || (auto_.on && !auto_.sound);
        if (!movie_->start(p, &err, silent ? MovieAudio::Off : MovieAudio::Device)) {
            log_line("Film %s übersprungen: %s", p.c_str(), err.c_str());
            movie_.reset();
        } else {
            log_line("Film: %s", p.c_str());
        }
    }
    if (!movie_) {
        flow_.movies_finished();
        if (flow_.state() == State::Menu) fe_->request_music();  // nach einem Film der Extras
        return;
    }
    bool running = movie_->update();
    if (sf_.esc || sf_.space) {  // Testskript überspringt wie das Original (Esc, Leertaste; 0x6A11DD)
        movie_->stop();
        running = false;
    }
    Image capture;
    if (draw_ && r_->begin_frame(0xff000000u)) {
        movie_->draw();
        draw_overlay(UiInput());
        r_->end_frame(shots_.empty() ? nullptr : &capture);
        save_shots(capture);
    }
    if (!running) {
        movie_.reset();
        if (movie_queue_.empty()) {
            flow_.movies_finished();
            if (flow_.state() == State::Menu) fe_->request_music();  // nach einem Film der Extras
        }
    }
}

void GameShell::frame_menu(const UiInput& in) {
    set_game_cursor(true);
    char info[160];
    std::snprintf(info, sizeof(info), "%s, %s %dx%d, VSync %s", r_->name(), window_mode_name(r_->display().mode),
                  r_->width(), r_->height(), r_->display().vsync ? "an" : "aus");
    fe_->set_display_info(info);
    net_->menu_frame(now_, *fe_);
    if (net_->joining()) {
        game::HeroChoice h;
        std::string msg;
        const int r = net_->poll_join(now_, &h, &msg);
        if (r > 0) {
            log_line("Sitzung: beigetreten, Klasse %u in der Welt der Klasse %u (%s)", h.hero_class, h.world_class,
                     h.underworld ? "Unterwelt" : "Ancaria");
            flow_.start_game(h);
        } else if (r < 0 || in.key_escape) {
            if (r == 0) net_->cancel_join(now_);
            fe_->open(Screen::Multiplayer);
            fe_->set_net_status(r < 0 ? "Beitritt gescheitert: " + msg : "Beitritt abgebrochen");
            log_line("Sitzung: %s", fe_->net_status().c_str());
        }
    }
    UiInput to_menu;
    const MenuKeys menu_keys = main_menu_keys(in, to_menu);
    Image capture;
    if (begin_ui_frame()) {
        fe_->frame(r_.get(), r_->width(), r_->height(), to_menu);
        // Mauszeiger des Originals auch in den Menüs (MOUSE_MAIN, Spitze am Punkt; initApp legt ihn bei 0x8173FE als
        // Zeiger der Menüs an, OpenSacred docs/re/cursor.md; im Orakel slice1a/p02-menu bei (1000, 600) zu sehen).
        game_ui_->begin(r_.get(), fe_->ui_scale(r_->width(), r_->height()), in);
        if (menu_.is_open()) draw_menu(*game_ui_, in, menu_keys);
        hud_.draw_cursor(*game_ui_, nullptr, in.mouse_x, in.mouse_y);
        draw_overlay(in);
        r_->end_frame(shots_.empty() && !rec_due_ ? nullptr : &capture);
        save_shots(capture);
    } else {
        fe_->frame(nullptr, r_->width(), r_->height(), to_menu);
        menu_without_frame(in, menu_keys);
    }
    handle_frontend_events();
}

void GameShell::handle_frontend_events() {
    for (const FrontendEvent& e : fe_->take_events()) {
        switch (e.kind) {
            case FrontendEvent::Kind::Quit:
                flow_.quit();
                break;
            case FrontendEvent::Kind::PlayMusic:
                log_line("Musik: %s", e.name.c_str());
                soundtrack_.play_music(e.name);
                break;
            case FrontendEvent::Kind::MusicVolume:
                soundtrack_.set_music_volume(e.value);
                break;
            case FrontendEvent::Kind::PlaySound: {
                const SoundHandle h = soundtrack_.sound(e.id, 0.8f, e.pan);
                if (e.name == "voice") voice_ = h;
                break;
            }
            case FrontendEvent::Kind::StopVoice:
                soundtrack_.stop(voice_);
                voice_ = 0;
                break;
            case FrontendEvent::Kind::ApplySettings: {
                settings_ = e.settings;  // z. B. "Intro-Filme überspringen" gilt ab sofort
                soundtrack_.set_effects_volume(float(settings_.opt.sfx_volume) / 128.0f);
                DisplaySettings d = e.settings.display();
                if (original_) d.width = 1024, d.height = 768;  // die gewählte Auflösung wird nur gespeichert
                // Die Aufnahme bleibt in 1920x1080, auch wenn der Lauf die Optionen bestätigt.
                const bool ok = rec_ || display_->apply(*r_, d);
                const bool saved = !auto_.on && save_settings(ini_, e.settings);
                log_line("Sitzung: Einstellungen übernommen (%s), %s", ok ? "Anzeige umgestellt" : "Anzeige abgelehnt",
                         saved ? "gespeichert" : "nicht gespeichert");
                break;
            }
            case FrontendEvent::Kind::StartGame: {
                game::HeroChoice h;
                h.hero_class = e.hero_class;
                h.difficulty = e.difficulty;
                h.name = e.name;
                h.underworld = e.underworld_campaign;
                h.hero_file = e.hero_file;
                log_line("Sitzung: Spiel starten, Klasse %u (%s), Schwierigkeit %d, %s", h.hero_class,
                         game::hero_tree_name(h.hero_class), h.difficulty, h.underworld ? "Unterwelt" : "Ancaria");
                if (e.multiplayer.mode != MultiplayerChoice::Mode::None)
                    start_multiplayer(h, e.multiplayer);
                else
                    flow_.start_game(h);
                break;
            }
            case FrontendEvent::Kind::RefreshSessions:
                net_->refresh_sessions(now_);
                break;
            case FrontendEvent::Kind::PlayMovie:
                extras_movie_ = true;
                flow_.game_movies({int(e.id)});
                break;
            case FrontendEvent::Kind::RefreshSaves:
                refresh_saves();
                break;
            case FrontendEvent::Kind::SaveGame:
            case FrontendEvent::Kind::LoadGame:
            case FrontendEvent::Kind::DeleteSave:
                handle_save_event(e);
                break;
            case FrontendEvent::Kind::ToMainMenu:
                esc_sub_ = 0;
                flow_.main_menu();
                break;
            case FrontendEvent::Kind::EscOptions:
                esc_sub_ = 1;
                fe_->open(Screen::Options);
                break;
            case FrontendEvent::Kind::EscSave:
                esc_sub_ = 2;
                fe_->open_saves(true);
                break;
            case FrontendEvent::Kind::EscContinue:
                flow_.resume();
                break;
        }
    }
}

void GameShell::refresh_saves() {
    fe_->set_saves(saves_.list(*fe_));
}

void GameShell::begin_load(int slot) {
    game::HeroChoice hc;
    if (!saves_.begin_load(slot, &hc)) return;
    esc_sub_ = 0;
    load_from_game_ = flow_.state() == State::GameMenu || flow_.state() == State::Playing;
    if (load_from_game_) flow_.main_menu();
    flow_.start_game(hc);
}

void GameShell::handle_save_event(const FrontendEvent& e) {
    const int slot = int(int32_t(e.id));
    if (e.kind == FrontendEvent::Kind::SaveGame)
        saves_.save(slot, e.name, session_.get(), interact_.get());
    else if (e.kind == FrontendEvent::Kind::LoadGame)
        begin_load(slot);
    else if (e.kind == FrontendEvent::Kind::DeleteSave)
        saves_.erase(slot);
}

void GameShell::set_weather(const std::string& kind, int value) {
    if (kind == "rain") weather_.force(game::WeatherKind::Rain, value);
    if (kind == "fog") weather_.force(game::WeatherKind::Fog, value);
    if (kind == "snow") weather_.force(game::WeatherKind::Snow, value);
    if (kind == "none" || kind == "off") weather_.force_none();
    if (kind == "release") weather_.release();
}

bool GameShell::loading_step() {
    // Phase 0: Welt (einmal für alle Sitzungen), 1: Sitzung in Schritten, 2: Darstellung und Modelle.
    const Clock budget;
    const flow::LoadPace pace = auto_.on ? flow::LoadPace::StepPerFrame : flow::LoadPace::ByClock;
    for (int done = 0; flow::load_another_step(done, budget.seconds(), pace); ++done) {
        switch (load_phase_) {
            case 0:
                if (!world_) {
                    world_ = std::make_unique<WorldData>(vfs_);
                    const char* slots = arg_value("-slots");
                    pages_ =
                        std::make_unique<scene::TexturePages>(*r_, world_->textures, slots ? std::atoi(slots) : 1024);
                    if (tex03_) pages_->add_archive(*tex03_);  // Items.pak +0x08 zählt über alle Archive
                    pages_->reserve(r_->height() > 1440 ? 10 : 8, 1);
                    streamer_ = std::make_unique<scene::Streamer>(vfs_);
                    actor_models_ = std::make_unique<scene::ActorModels>(*models_);
                }
                load_phase_ = 1;
                return false;  // ein Bild zeigen
            case 1:
                if (session_->load_step()) load_phase_ = 2;
                break;
            case 2: {
                original_camera_.reset();
                scene_ = std::make_unique<scene::WorldScene>(*r_, *world_, session_->store(), *pages_, streamer_.get());
                if (auto_.on) scene_->load_sectors_at_once();
                game::GameSession* s = session_.get();
                scene_->building_state = [s](uint32_t bi) { return s->game().building_state(bi); };
                scene_->fade_radius = session_->data().balance.f32(BalanceTable::kTransSize);
                scene_->fade_alpha = session_->data().balance.f32(BalanceTable::kTransValu);
                actor_models_->set_motion_table(&session_->data().motions);
                session_->combat().set_motion_lookup(scene::fight_motion_lookup(*actor_models_, session_->types()));
                session_->combat().set_bone_lookup(scene::fight_bone_lookup(*actor_models_, session_->types()));
                session_->host().set_clip_lookup([m = actor_models_.get(), ses = session_.get()](int32_t t, int slot) {
                    return m->slot_duration(ses->types().get(t).model, slot);
                });
                flow::apply_cheat_state(*session_, cheats_);  // god, kill, unseen, arts, Marke im Spielstand
                actors_ = std::make_unique<scene::ActorScene>(*session_, *actor_models_, *lookup_, *pages_);
                weather_view_ = std::make_unique<scene::WeatherView>(*pages_, *lookup_);
                weather_ = game::Weather();
                particles_.clear();
                forge_fx_ = {};
                gun_fx_.clear();
                rain_voice_ = 0;
                if (weather_arg_) {  // -weather rain|fog|snow|none, mit :Stärke (Vorgabe 60)
                    const std::string w = weather_arg_;
                    const size_t colon = w.find(':');
                    set_weather(w.substr(0, colon), colon == std::string::npos ? 60 : std::atoi(w.c_str() + colon + 1));
                }
                const game::CellPos st = session_->start_cell();
                const int n = actors_->preload_around(st.x, st.y, 96, cache_time_);
                log_line("Sitzung: %d Modelle um den Start vorgeladen (%.0f ms)", n, actor_models_->stats().load_ms);
                net_->enter_game(*session_, *actor_models_, *lookup_, *pages_);
                load_phase_ = 3;
                return false;
            }
            case 3:
                return true;
            default:
                return true;
        }
    }
    return load_phase_ == 3;
}

void GameShell::frame_startup() {
    // Ladebild nach den Logos wie initApp im Original: erst der leere Balken (drawLoadingScreen(0, 0), 0x816E37), dann
    // die Schritte mit UI_SetLoadingProgress (0x75B2E0, Prozent und Name, 0x816E4F bis 0x8170E2). Die Engine hat
    // ihre Daten schon vor den Logos geladen (open_frontend); sie zeigt jeden Schritt ein Bild lang und baut die
    // Ladezeit des Originals nicht nach.
    static const struct {
        const char* name;
        int percent;
    } kSteps[] = {{"", 0},       {"TypeManager", 30}, {"TextureLoader", 50}, {"still TextureManager", 60},
                  {"Fonts", 70}, {"Balancing", 80},   {"Ready", 100}};
    const int n = int(sizeof(kSteps) / sizeof(kSteps[0]));
    if (startup_step_ == 0 && fe_->screen() != Screen::Loading) fe_->open(Screen::Loading);
    fe_->set_loading_progress(kSteps[startup_step_].percent / 100.0f);
    fe_->set_loading_step(kSteps[startup_step_].name);
    Image capture;
    if (begin_ui_frame()) {
        fe_->frame(r_.get(), r_->width(), r_->height(), UiInput());  // keine Eingabe, wie im Original
        draw_overlay(UiInput());
        r_->end_frame(shots_.empty() && !rec_due_ ? nullptr : &capture);
        save_shots(capture);
    }
    // Ereignisse nicht abholen: die Musikanforderung des Frontends (Konstruktor) gehört dem ersten Menübild.
    if (++startup_step_ < n) return;
    startup_step_ = 0;
    fe_->set_loading_step("");
    fe_->set_loading_progress(0);
    fe_->open(Screen::Main);
    flow_.startup_done();
}

void GameShell::frame_loading() {
    bool done = false;
    try {
        done = loading_step();
    } catch (const std::exception& e) {
        log_line("Sitzung: Laden fehlgeschlagen: %s", e.what());
        saves_.cancel_pending();
        start_tp_ = nullptr;
        jump_.reset();
        leave_game();
        net_->leave(now_);
        flow_.loading_failed();
        fe_->open(Screen::Main);
        return;
    }
    float p = 0.05f;
    if (load_phase_ >= 1 && session_) p = 0.10f + 0.80f * session_->progress();
    if (load_phase_ == 2) p = 0.954f;
    if (load_phase_ >= 3) p = 1.0f;
    // Schritte des Originals beim neuen Spiel (0x60AD25 bis 0x60C4D4, Prozent in Klammern): Initializing (0),
    // Mixloader (10), Views (30), Initgame (60), Initquest (70), Openquest (90), Scripts (98), Ready (100). Der Balken
    // springt von Schritt zu Schritt; die Engine ordnet ihren Fortschritt nach diesen Schwellen zu.
    // Beim Schritt Scripts steht der Balken im Orakel (slice1a p05-laden-002 und -003, 1,2 und 1,8 s nach dem Klick)
    // bei einer Füllung von 754 und 755 Pixeln, das sind 95,3 bis 95,5 Prozent statt der 98 aus dem Code: der Wert
    // wächst dort offenbar langsam; die Engine nimmt 95,4.
    static const struct {
        float percent;
        const char* name;
    } kLoadSteps[] = {{0, "Initializing"}, {10, "Mixloader"}, {30, "Views"},      {60, "Initgame"},
                      {70, "Initquest"},   {90, "Openquest"}, {95.4f, "Scripts"}, {100, "Ready"}};
    int step = 0;
    for (int k = 0; k < 8; ++k)
        if (p * 100.0f + 0.001f >= kLoadSteps[k].percent) step = k;
    const char* step_name = kLoadSteps[step].name;
    float shown = kLoadSteps[step].percent / 100.0f;
    // Spielstand (Orakel saves-run, s10 und s16): aus dem Spiel ein Balken ohne Schrittnamen, der durchläuft; aus dem
    // Hauptmenü die Schritte Mixloader, Initgame und "Loading savegame" bei 3, 6 und 94,9 Prozent (Füllungen 44, 67
    // und 751 Pixel).
    if (saves_.pending()) {
        if (load_from_game_) {
            step_name = "";
            shown = p;
        } else {
            step_name = p < 0.30f ? "Mixloader" : (p < 0.90f ? "Initgame" : "Loading savegame");
            shown = p < 0.30f ? 0.03f : (p < 0.90f ? 0.06f : 0.949f);
        }
    }
    fe_->set_loading_step(step_name);
    fe_->set_loading_progress(shown);
    Image capture;
    if (begin_ui_frame()) {
        fe_->frame(r_.get(), r_->width(), r_->height(), UiInput());  // keine Eingabe: Laden läuft durch
        draw_overlay(UiInput());
        r_->end_frame(shots_.empty() && !rec_due_ ? nullptr : &capture);
        save_shots(capture);
    }
    fe_->take_events();
    if (!done) return;
    const game::GameSession& s = *session_;
    log_line(
        "Sitzung geladen: %s, Start (%d, %d, Ebene %d), Startskript %zu Kreaturen, %zu Objekte, zusammen %zu "
        "Kreaturen, %zu Objekte, %.2f s",
        s.hero_setup().script_tree.c_str(), s.start_cell().x, s.start_cell().y, s.start_cell().floor,
        s.start_creatures(), s.start_objects(), s.population().living_creatures(), s.population().present_objects(),
        s.load_seconds());
    view_ = game::View();
    view_.width = r_->width();
    view_.height = r_->height();
    const char* zoom_arg = arg_value("-zoom");
    zoom_base_ = zoom_arg ? (std::max)(0.25, std::atof(zoom_arg)) : game::default_zoom(view_.height);
    view_.zoom = zoom_base_;
    follow_ = true;
    game_time_ = 0;
    std::vector<int> cues = session_->host().take_movies();
    if (saves_.pending()) {
        // Spielstand: den Zustand in die frisch geladene Sitzung spielen; kein Intro, kein Kapitelfilm.
        if (!saves_.apply_pending(*session_, *interact_)) {
            start_tp_ = nullptr;
            leave_game();
            net_->leave(now_);
            flow_.loading_failed();
            fe_->open(Screen::Main);
            return;
        }
        apply_start_teleport();  // überschreibt die gespeicherte Position
        flow_.loading_done({}, false);
        return;
    }
    apply_start_teleport();
    apply_start_wear();
    const bool jumping = jump_.has_value();
    if (jumping) {
        arrive_jump(*jump_);
        jump_.reset();
        cues.clear();
    }
    flow_.loading_done(cues, !jumping && !arg_flag("-no-intro"));
}

void GameShell::apply_start_teleport() {
    // -gold N: Gold zum Ausprobieren von Schmied und Pferdehändler, einmal und wie die Cheats nicht im Original-Modus.
    if (!gold_given_ && !original_ && session_ && session_->has_character())
        if (const char* g = arg_value("-gold")) {
            session_->character().inventory().add_gold(uint32_t((std::max)(0, std::atoi(g))));
            session_->mark_cheated();
        }
    gold_given_ = true;
    // -tp CX,CY[,E]: gleich an den Ort, an dem gearbeitet wird; nur beim Start, nicht bei späterem Laden.
    if (!start_tp_) return;
    game::CellPos c{0, 0, 0};
    if (std::sscanf(start_tp_, "%d,%d,%d", &c.x, &c.y, &c.floor) >= 2) teleport(c);
    start_tp_ = nullptr;
}

void GameShell::apply_start_wear() {
    // -wear TYP,TYP,...: Gegenstände ohne Prüfung der Anforderungen in freie Plätze legen (zum Ausprobieren, was am
    // Helden zu sehen ist); nur beim Start.
    if (!start_wear_ || !session_ || !session_->has_character()) return;
    session_->mark_cheated();
    game::HeroInventory& inv = session_->character().inventory();
    const int hero_class = int(session_->hero_setup().hero_class);
    for (const char* p = start_wear_; p && *p; p = std::strchr(p, ','), p = p ? p + 1 : nullptr) {
        const uint32_t type = uint32_t(std::atoi(p));
        if (!type || type >= session_->data().items.size()) continue;
        const game::InventoryItem it = game::make_inventory_item(session_->data(), type);
        const int slot = rules::first_free_slot(hero_class, inv.worn(), it.category, type, it.weapon_kind);
        // Was keinen Platz hat (Runen) oder dessen Platz schon voll ist, kommt in den Rucksack.
        const bool ok = slot >= 0 ? inv.add_equipped(it, slot) != 0 : inv.add_item(it) != 0;
        log_line("wear %u: Platz %d%s", type, slot, ok ? "" : " (nicht angelegt)");
    }
    start_wear_ = nullptr;
}

void GameShell::teleport(const game::CellPos& c) {
    if (!session_) return;
    session_->game().place_hero(c);
    follow_ = true;
    log_line("tp %d,%d Ebene %d", c.x, c.y, session_->game().hero().floor);
}

// Auto-Save (autosave_play.h): die Einstellung gilt nie im Original-Modus, unter dem Autopiloten, im Hintergrund (außer
// mit -autosave-minutes) und als Gast im Mehrspieler; -autosave-minutes M schaltet ihn für diesen Lauf an (kürzer als
// in der Einstellung erlaubt).
void GameShell::autosave_frame(double dt, const flow::FoeSurvey& foes) {
    flow::AutosaveContext where;
    where.original_mode = original_;
    where.autopilot = auto_.on;
    static const bool background = background_mode();  // every frame, the variable is set before the loop
    where.background = background;
    where.multiplayer_guest = net_->is_guest();
    where.jumped = jumped_;
    const char* minutes = arg_value("-autosave-minutes");
    autosave_.configure(settings_, where, minutes ? std::atof(minutes) : 0.0);
    if (!interact_) return;
    AutosaveScene scene;
    scene.dt = dt;
    scene.running = flow_.game_running();
    scene.covered = interact_->blocks_world() || hud_.any_window_open() || maps_.world_open() || book_.is_open();
    scene.menu_open = menu_.is_open();
    scene.loading = saves_.pending();
    scene.foes = foes;
    if (autosave_.frame(scene, saves_, *session_, *interact_) && menu_.is_open())
        menu_.set_status(autosave_.status(menu_.language() == MenuLanguage::German));
}

// Erfolge (achievement_play.h): die Einstellung gilt nie im Original-Modus (der Autopilot erzwingt ihn) und nicht in
// einer Mehrspielersitzung; das Konto schreibt es nicht im Hintergrund und nicht unter einem Testskript.
void GameShell::achievements_frame(double dt) {
    AchievementContext where;
    where.original_mode = original_;
    where.multiplayer = net_->in_session();
    static const bool background = background_mode();  // every frame, the variable is set before the loop
    where.persist = !background && !script_ && !pilot_;
    where.german = menu_.language() == MenuLanguage::German;
    where.dt = dt;
    achievements_.update(*session_, settings_, where);
}

// Ab dem Zustand "Spiel läuft" melden Kampf, Quests, Gold und Beute dem Ereignisbus (GameSession::start_events).
void GameShell::start_events() {
    if (session_) session_->start_events();
}

// Einstellungen aus dem internen Menü: gelten sofort, soweit sie live gelten können (Lautstärken, Oberflächengröße,
// Optionen des Spiels), und gehen in dieselbe sacred.ini wie die des Optionsfensters. Was einen Neustart braucht
// (vsync), steht danach in der Datei.
void GameShell::apply_tip_compare() {
    tip_compare_.on = rules::compare_tooltip_active(settings_.compare_tooltip, original_);
    tip_compare_.language = tip_language_;
    hud_.set_compare(tip_compare_);
    hud_.set_original_frame(original_);
    trade_.window().set_compare(tip_compare_);
    chest_play_.window().set_compare(tip_compare_);
}

// Ein Fenster, das die gemeinsame Truhe nicht neben sich duldet: Dialog, Händler, Schmied, Pferd, Teleporter, Karten.
bool GameShell::other_window_open() const {
    return (interact_ && (interact_->window_open() || interact_->trading() || interact_->smithing() ||
                          interact_->mastering() || interact_->horse_window_open() || interact_->portal_menu().open)) ||
           maps_.world_open() || book_.is_open();
}

void GameShell::apply_loot_filter() {
    rules::LootFilterState st;
    st.config = settings_.loot;
    st.original_mode = original_;
    st.reveal = manual() && settings_.loot_key != settings_.menu_key && window_->key_down(settings_.loot_key);
    interact_view_.set_loot_filter(st);
}

void GameShell::read_loot_arg() {
    const char* m = arg_value("-loot-filter");
    if (m && !rules::parse_loot_mode(m, &settings_.loot.mode))
        log_line("Sitzung: -loot-filter %s ist nicht off, dim oder hide, es bleibt %s", m,
                 rules::loot_mode_name(settings_.loot.mode));
}

void GameShell::apply_menu_settings(const UiSettings& changed) {
    UiSettings s = changed;
    s.mode = fe_->settings().mode;  // Alt+Enter ändert den Modus nur dort
    settings_ = s;
    fe_->set_settings(s);
    apply_performance_settings();
    soundtrack_.set_music_volume(float(s.music_volume) / 100.0f);
    soundtrack_.set_effects_volume(float(s.opt.sfx_volume) / 128.0f);
    const bool saved = !auto_.on && save_settings(ini_, s);
    log_line("Menü: Einstellungen übernommen, %s", saved ? "gespeichert" : "nicht gespeichert");
}

void GameShell::apply_menu_command(const MenuCommand& c) {
    if (c.kind == MenuCommand::Kind::Teleport) return jump(c);
    if (c.kind != MenuCommand::Kind::Set && !session_) return menu_.set_status("No game");
    switch (c.kind) {
        case MenuCommand::Kind::SaveNow:
            autosave_.request_now();
            menu_.set_status(autosave_.status(menu_.language() == MenuLanguage::German));
            break;
        case MenuCommand::Kind::OpenChest: {
            const std::string why =
                chest_play_.open(*session_, menu_.language() == MenuLanguage::German, other_window_open());
            if (why.empty())
                menu_.close();
            else
                menu_.set_status(why);
            break;
        }
        case MenuCommand::Kind::Cheat: {
            const std::string msg = flow::apply_cheat(*session_, cheats_, c.cheat);
            menu_.set_status(msg);
            log_line("Cheat: %s", msg.c_str());
            break;
        }
        case MenuCommand::Kind::Teleport:
            break;  // jump, above
        case MenuCommand::Kind::Set:
            if (c.id == "dev_weather") {
                set_weather(c.text == "sectors" ? "release" : c.text, 60);
            } else if (c.id == "dev_turbo") {
                turbo_ = c.text == "off" ? 1 : (std::max)(1, std::atoi(c.text.c_str()));
            } else if (c.id == "dev_daytime") {
                // Stellt Uhr und Licht auf die volle Stunde (die Spielzeit läuft weiter, siehe -daytime).
                const int elapsed = int((session_ ? session_->time() : 0.0) * game::kGameSecondsPerSecond / 60.0);
                day_start_ =
                    ((c.value * 60 - elapsed) % game::kMinutesPerDay + game::kMinutesPerDay) % game::kMinutesPerDay;
            }
            log_line("Menü: %s = %s", c.id.c_str(), c.text.empty() ? std::to_string(c.value).c_str() : c.text.c_str());
            break;
    }
}

bool GameShell::menu_key(bool keys, MenuKeys& out) {
    if (!menu_.capturing()) return keys_.edge(*window_, fe_->settings().menu_key) && keys;
    // Tastenfangzeile: die nächste erlaubte Taste wird die Taste des Menüs (Esc bricht ab).
    for (int vk = 1; vk < 255; ++vk)
        if (menu_.capture_allowed(vk) && keys_.edge(*window_, vk) && keys) out.captured = vk;
    return false;
}

void GameShell::toggle_menu() {
    // Ein Testskript darf es ausdrücklich fordern, auch im Hintergrundmodus (HANDBUCH 18 und 30).
    if (sf_.key_f10 && script_ && !pilot_) menu_.set_allowed(true);
    if (!menu_.is_open()) menu_.load(fe_->settings());
    menu_.toggle();
    log_line("Menü: %s", menu_.is_open() ? "offen" : "zu");
}

void GameShell::load_menu_places() {
    if (!cheats_.developer || !menu_.places().empty()) return;
    try {
        menu_.set_places(flow::load_places(vfs_));
        log_line("Teleporter: %zu Orte", menu_.places().size());
    } catch (const std::exception& e) {
        log_line("Teleporter: %s", e.what());
    }
}

MenuKeys GameShell::menu_input(bool may_open, bool keys, int wheel) {
    MenuKeys out;
    const bool toggle = menu_key(keys, out);
    if (may_open && (sf_.key_f10 || toggle))
        toggle_menu();
    else if (toggle)
        log_line("Menü: hier nicht (Karte, Questbuch, Esc-Menü oder Beitritt)");
    menu_.set_developer(cheats_.developer && !net_->in_session());
    if (!menu_.is_open()) return out;
    load_menu_places();
    // Tabulator wie die Rad-Tasten: eine Flanke je Bild, mit Umschalt rückwärts.
    const bool k_tab = keys_.edge(*window_, VK_TAB), k_next = keys_.edge(*window_, VK_NEXT);
    const bool k_prev = keys_.edge(*window_, VK_PRIOR), shift = manual() && window_->key_down(VK_SHIFT);
    out.next_tab = sf_.page_down || (keys && (k_next || (k_tab && !shift)));
    out.prev_tab = sf_.page_up || (keys && (k_prev || (k_tab && shift)));
    out.wheel = wheel;
    return out;
}

MenuKeys GameShell::main_menu_keys(const UiInput& in, UiInput& to_frontend) {
    const int wheel = manual() ? window_->take_wheel() / 120 : 0;
    const bool was_open = menu_.is_open();
    const MenuKeys keys = menu_input(!net_->joining(), manual(), wheel);
    if (in.key_escape && menu_.is_open()) menu_.back();
    if (was_open || menu_.is_open())
        to_frontend.mouse_x = in.mouse_x, to_frontend.mouse_y = in.mouse_y;
    else
        to_frontend = in;
    return keys;
}

void GameShell::draw_menu(Ui& ui, const UiInput& in, const MenuKeys& keys) {
    if (session_) achievements_.feed(menu_, *session_);
    menu_.frame(ui, in, keys, cheats_);
    for (const MenuCommand& cmd : menu_.take_commands()) apply_menu_command(cmd);
    UiSettings changed;
    if (menu_.take_settings(&changed)) apply_menu_settings(changed);
}

void GameShell::menu_without_frame(const UiInput& in, const MenuKeys& keys) {
    if (!menu_.is_open()) return;
    game_ui_->begin(nullptr, fe_->ui_scale(r_->width(), r_->height()), in);
    draw_menu(*game_ui_, in, keys);
}

void GameShell::jump(const MenuCommand& c) {
    menu_.close();
    if (session_ && c.hero_mode != TeleportHero::NewGame) return arrive_jump(c);
    // A new hero: from the main menu always, from a game when asked for. The running game is left unsaved.
    jump_ = c;
    if (session_) flow_.main_menu();
    game::HeroChoice h;
    h.hero_class = c.hero_class;
    h.name = "Tester";
    flow_.start_game(h);
}

void GameShell::arrive_jump(const MenuCommand& c) {
    if (!session_) return;
    jumped_ = true;
    session_->mark_cheated();
    if (c.hero_mode == TeleportHero::Everything) flow::give_everything(*session_);
    const bool ok = flow::arrive(*session_, c.x, c.y);
    follow_ = true;
    const game::Hero& h = session_->game().hero();
    log_line("Teleporter: %s %d,%d -> %d,%d %s", c.text.c_str(), c.x, c.y, h.cell_x(), h.cell_y(),
             ok ? "ok" : "kein freier Platz");
    menu_.set_status((ok ? "Jumped to " : "No free spot at ") + c.text);
}

// -menukey NAME|ZAHL: Taste des internen Menüs für diesen Lauf (vor dem Frontend, das die Einstellungen übernimmt).
void GameShell::read_menu_key_arg() {
    const char* k = arg_value("-menukey");
    if (!k) return;
    const int vk = key_code(k);
    if (menu_key_allowed(vk))
        settings_.menu_key = vk;
    else
        log_line("Sitzung: -menukey %s ist keine erlaubte Taste, es bleibt %s", k,
                 key_name(settings_.menu_key).c_str());
}

// Beim Start: Sprache, Erlaubnis (nie im Hintergrundmodus und im Autopiloten), Freischaltung und die Werte der
// Entwickler-Schalter nach den Startschaltern.
void GameShell::init_menu() {
    // Sprache: die der Windows-Oberfläche (die Spieldaten haben eine feste Sprache); -menulang de|en geht vor.
    const char* lang = arg_value("-menulang");
    const bool german = lang ? std::string(lang) == "de" : system_language_is_german();
    menu_.set_language(german ? MenuLanguage::German : MenuLanguage::English);
    tip_language_ = german ? hud::TipLanguage::German : hud::TipLanguage::English;
    // Die Reiter Cheats, Teleporter und Entwickler gibt es nie im Original-Modus und nie im Autopiloten (auch nicht im
    // Erkundungslauf).
    cheats_.developer = !auto_.on && !original_ && arg_flag("-cheat-menu");
    if (cheats_.developer) log_line("Cheats: Entwickler-Reiter im internen Menü freigeschaltet");
    menu_test_ = std::getenv("SACRED_MENU_TEST") != nullptr;
    menu_.set_allowed(!auto_.on && (!background_mode() || menu_test_));
    menu_.set_developer(cheats_.developer);
    menu_.load(fe_->settings());
    const int turbo = turbo_ >= 16 ? 3 : turbo_ >= 8 ? 2 : turbo_ >= 4 ? 1 : 0;
    menu_.preset("dev_turbo", turbo);
    menu_.preset("dev_daytime", (day_start_ / 60) % 24);
    if (weather_arg_) {
        const std::string w = weather_arg_;
        const char* names[] = {"rain", "fog", "snow", "none"};
        for (int i = 0; i < 4; ++i)
            if (w.compare(0, std::string(names[i]).size(), names[i]) == 0) menu_.preset("dev_weather", i + 1);
    }
}

void GameShell::leave_game() {
    set_game_cursor(false);
    autosave_.reset();
    achievements_.reset();
    jumped_ = false;
    chest_play_.close();
    hud_.set_inventory_open(false);
    book_.reset();
    maps_.reset();
    net_->drop_world();
    actors_.reset();
    scene_.reset();
    interact_.reset();  // hängt an der Sitzung
    item_sink_.reset();
    mod_scripts_.reset();
    session_.reset();
    load_phase_ = 0;
    cinema_bars_ = 0;
}

void GameShell::frame_game(const UiInput& in, double dt) {
    game::GameSession& s = *session_;
    game::Game& g = s.game();
    view_.width = r_->width();
    view_.height = r_->height();
    const bool running = flow_.game_running();
    if (mod_scripts_ && running) mod_scripts_->frame(dt);
    bool esc_used = false;

    // Kampf (docs/module-combat.md): angreifbare Kreatur unter dem Zeiger, sonst gibt der Klick den Angriff auf.
    // true: der Klick ist verbraucht (Angriff, oder der Held liegt tot bzw. schlägt gerade zu).
    const auto foe_at = [&](double mx, double my) {
        return s.has_combat() ? combat_view_.pick(s, actors_->hits(), view_, float(mx), float(my)) : 0u;
    };
    const bool items_first = this->manual() && window_->key_down(VK_MENU);  // Alt (0x626F1C)
    auto combat_click = [&](double mx, double my) {
        if (!s.has_combat()) return false;
        game::Combat& cb = s.combat();
        if (cb.hero_dead()) return true;
        const uint32_t enemy = foe_at(mx, my);
        if (ctrl_) {  // Strg+Klick: von der Stelle aus (0x52EE90), auf die Kreatur oder in die Richtung
            game::CellPos c;
            if (!game::screen_to_cell(s.terrain(), view_, mx, my, g.hero().floor, c)) return false;
            game::WayPoint to;
            game::click_point(view_, mx, my, c, to.x, to.y);
            log_line("Klick %.0f,%.0f -> Schlag von der Stelle, Kreatur %u", mx, my, enemy);
            return cb.attack_here(to.x, to.y, enemy);
        }
        if (enemy && cb.attack(enemy)) {
            attack_press_ = true;
            log_line("Klick %.0f,%.0f -> Angriff auf Kreatur %u", mx, my, enemy);
            return true;
        }
        cb.cancel();
        // Ein Klick während eines Schlags wartet ihn ab (fight.md "The hero's attack").
        return cb.hero().phase == game::HeroFight::Phase::Strike;
    };
    const game::Gait gait = shift_ ? game::Gait::Walk : game::Gait::Run;
    auto target = [&](double mx, double my, const game::CellPos& c) {
        game::WayPoint to;
        game::click_point(view_, mx, my, c, to.x, to.y);
        return to;
    };
    auto click_at = [&](double mx, double my) {
        if (s.has_combat()) s.combat().arts().cancel_order();  // ein Linksklick gibt eine wartende Kunst auf
        // Umschalt und Klick auf das eigene, stehende Pferd: absteigen (0x6172C0, docs/module-horses.md).
        if (shift_ && s.has_horses() && s.horses().riding() && g.hero().anim == game::Gait::Stand)
            for (const scene::ActorHit& h : actors_->hits())
                if (h.kind == scene::ActorHit::Hero && mx >= h.x0 && mx <= h.x1 && my >= h.y0 && my <= h.y1) {
                    log_line("Klick %.0f,%.0f -> absteigen", mx, my);
                    return s.horses().dismount();
                }
        game::CellPos c;
        const bool have_cell = game::screen_to_cell(s.terrain(), view_, mx, my, g.hero().floor, c);
        if (interact_) {
            // Ein Fenster offen: der Held handelt auf keinen Klick in die Welt (OpenSacred, im Original gesehen).
            if (interact_->blocks_world() || portal_view_.over(*interact_, float(mx), float(my))) return false;
            if (ctrl_ && combat_click(mx, my)) return true;  // Strg greift an, spricht und hebt nicht auf
            const uint32_t foe = combat_view_.pick_drawn(s, actors_->hits(), float(mx), float(my));
            const InteractHover h = interact_view_.pick(*interact_, s, actors_->hits(), float(mx), float(my),
                                                        have_cell ? &c : nullptr, foe, items_first);
            if (h.valid() && interact_view_.click(*interact_, h)) {
                log_line("Klick %.0f,%.0f -> %s %u", mx, my, h.kind == scene::ActorHit::Creature ? "Kreatur" : "Objekt",
                         h.id);
                return true;
            }
            if (!ctrl_ && combat_click(mx, my)) return true;
            if (const uint32_t gate = portal_view_.pick_gate(float(mx), float(my))) {
                press_on_ui_ = true;  // gehalten nicht in Richtung des Zeigers weiterlaufen: er steht über dem Tor
                return interact_->click_gate(gate);
            }
            // Klickflächen der Skripte; ohne walk_press_, sonst liefe die Funktion beim Loslassen noch einmal.
            if (interact_->click_event_at(view_, mx, my, have_cell ? &c : nullptr)) return true;
            if (!have_cell) return false;
            const game::WayPoint to = target(mx, my, c);
            const bool ok = interact_->click_cell(c, &to, gait);
            walk_press_ = ok;
            log_line("Klick %.0f,%.0f -> Zelle %d,%d Ebene %d: %s", mx, my, c.x, c.y, c.floor, ok ? "Weg" : "kein Weg");
            return ok;
        }
        if (combat_click(mx, my)) return true;
        if (!have_cell) return false;
        const game::WayPoint to = target(mx, my, c);
        const bool ok = g.walk_to(to.x, to.y, c.floor, gait);
        walk_press_ = ok;
        log_line("Klick %.0f,%.0f -> Zelle %d,%d Ebene %d: %s", mx, my, c.x, c.y, c.floor, ok ? "Weg" : "kein Weg");
        return ok;
    };

    // An item on the pointer lands beside the hero; with something under the pointer nothing happens (0x617695).
    auto throw_item = [&](double mx, double my) {
        game::CellPos c;
        const bool have_cell = game::screen_to_cell(s.terrain(), view_, mx, my, g.hero().floor, c);
        const uint32_t foe = combat_view_.pick_drawn(s, actors_->hits(), float(mx), float(my));
        if (foe || interact_view_
                       .pick(*interact_, s, actors_->hits(), float(mx), float(my), have_cell ? &c : nullptr, foe, false)
                       .valid())
            return;
        double x = 0, y = 0;
        game::px_to_units(view_.world_x(mx), view_.world_y(my), x, y);
        if (hud::throw_held(s.character().inventory(), *interact_, x, y)) log_line("Klick %.0f,%.0f -> Wurf", mx, my);
    };

    // Skriptbefehle des Spiels
    for (const flow::ScriptStep& st : sf_.game) {
        switch (st.kind) {
            case flow::ScriptStep::Kind::Walk: {
                const bool ok =
                    g.walk_to_cell(game::CellPos{int(st.v[0]), int(st.v[1]), st.count > 2 ? int(st.v[2]) : -1});
                log_line("walk %d,%d: %s", int(st.v[0]), int(st.v[1]), ok ? "Weg" : "kein Weg");
                break;
            }
            case flow::ScriptStep::Kind::Camera:
                follow_ = false;
                view_.center_on_units(game::cell_center_units(int(st.v[0])), game::cell_center_units(int(st.v[1])));
                break;
            case flow::ScriptStep::Kind::Follow:
                follow_ = true;
                break;
            case flow::ScriptStep::Kind::Zoom:
                view_.zoom = (std::max)(0.25, st.v[0]);
                break;
            case flow::ScriptStep::Kind::Say:
                net_->say(st.text);
                log_line("say %s", st.text.c_str());
                break;
            case flow::ScriptStep::Kind::Attack: {
                // Testskript: nächste angreifbare Kreatur angreifen, bis sie tot ist.
                if (!s.has_combat()) break;
                const uint32_t id = s.combat().nearest_enemy(st.count > 0 ? st.v[0] : 1500.0);
                const bool ok = id && s.combat().attack_until_dead(id);
                log_line("attack: Kreatur %u %s", id, ok ? "angegriffen" : "keine");
                break;
            }
            case flow::ScriptStep::Kind::Spawn: {
                // Testskript: feindliche Kreaturen um eine Zelle (für Bilder; Stufe nach den Spawnwerten des Sektors).
                const int n = (std::max)(1, std::atoi(st.text.c_str()));
                int made = 0;
                for (int i = 0; i < n * 8 && made < n; ++i) {
                    const int cx = int(st.v[1]) + (i % 5) - 2, cy = int(st.v[2]) + (i / 5) % 5 - 2;
                    if (!s.terrain().walkable(cx, cy, g.hero().floor)) continue;
                    game::Creature c;
                    c.type = int32_t(st.v[0]);
                    c.hostile = true;
                    c.flags = 1;
                    c.flags_set = true;
                    c.origin = game::Origin::Script;
                    c.x = c.home_x = game::cell_center_units(cx) + made * 7.0;
                    c.y = c.home_y = game::cell_center_units(cy);
                    c.floor = c.home_floor = g.hero().floor;
                    s.population().add_creature(c);
                    ++made;
                }
                log_line("spawn %d x Typ %d um %d,%d", made, int(st.v[0]), int(st.v[1]), int(st.v[2]));
                break;
            }
            case flow::ScriptStep::Kind::Weather:
                set_weather(st.text, int(st.v[0]));
                log_line("weather %s %d", st.text.c_str(), int(st.v[0]));
                break;
            case flow::ScriptStep::Kind::Effect: {
                // Testskript: ein System des Partikelbefehls am Helden (für Bilder und zum Ausprobieren).
                game::ParticleRequest q;
                q.name = "hero";
                q.n[2] = int32_t(uint32_t(st.v[1]) & 0xFFFFFFu);
                q.n[3] = int32_t(st.v[0]);
                q.count = 4;
                q.statue = int(st.v[0]) == 2;
                for (const uint32_t id : scene::emit_script_particles(particles_, s, {q}))
                    if (bank_) soundtrack_.sound(id, 1.0f);
                log_line("fx %d: %zu Systeme", int(st.v[0]), particles_.systems());
                break;
            }
            case flow::ScriptStep::Kind::Teleport:
                teleport(game::CellPos{int(st.v[0]), int(st.v[1]), st.count > 2 ? int(st.v[2]) : 0});
                break;
            case flow::ScriptStep::Kind::Save:
                saves_.save(int(st.v[0]), "SKRIPT " + std::to_string(int(st.v[0])), session_.get(), interact_.get());
                break;
            case flow::ScriptStep::Kind::Load:
                begin_load(int(st.v[0]));
                break;
            case flow::ScriptStep::Kind::Trace:
                if (st.text == "off")
                    trace_.close();
                else if (!trace_.open(st.text, st.count > 0 ? int(st.v[0]) : -1))
                    log_line("trace %s: nicht zu öffnen", st.text.c_str());
                break;
            default:
                break;
        }
    }

    // Spieloberfläche (engine/hud): erst die Logik, gezeichnet wird nach der Welt. Sie nimmt Klicks über Leiste
    // und Fenstern, die Tasten I, C, Leertaste und Esc, solange ein Fenster offen ist.
    hud::HudFrame hf;
    bool art_click = false;  // rechte Taste in die Welt: Kampfkunst
    const double day_minutes = day_start_ + s.time() * game::kGameSecondsPerSecond / 60.0;
    set_game_cursor(true);
    // Chat im Mehrspieler: Enter öffnet die Eingabe; solange sie offen ist, gehören Tasten ihr.
    const bool chat_used = running && net_->chat_input(in);
    // Internes Menü (#3795, HANDBUCH 37): die Taste menu_key (Vorgabe F10) öffnet und schließt es, solange es offen
    // ist, gehören ihm die Tasten wie dem Chat. Jede Taste wird hier genau einmal je Bild abgefragt (KeyEdges).
    const bool manual_keys = this->manual() && !chat_used;
    const int wheel = this->manual() ? window_->take_wheel() / 120 : 0;  // Rasten; ein Rad außerhalb des Menüs verfällt
    // Weltkarte und Questbuch zeichnen über dem Menü: bei ihnen gibt es keines.
    const bool covered = maps_.world_open() || book_.is_open();
    const MenuKeys menu_keys = menu_input(running && !covered, manual_keys, wheel);
    if (!running || covered) menu_.close();
    const bool menu_typing = menu_.is_open();
    portal_view_.set_map_mode(stone_map_wanted());
    const bool chat_open = chat_used || net_->chat_open() || menu_typing;
    if (running && s.has_character() && !(interact_ && interact_->window_open())) {
        const bool manual = this->manual() && !chat_open;
        hud::HudInput hi;
        hi.mouse_x = in.mouse_x;
        hi.mouse_y = in.mouse_y;
        // Ein Klick auf das Menü gehört nicht der Oberfläche darunter.
        hi.left_pressed = in.mouse_pressed && !menu_.over(in.mouse_x, in.mouse_y);
        const bool right = sf_.right || (manual && window_->mouse_right());
        hi.right_pressed = right && !prev_right_;
        prev_right_ = right;
        const bool k_i = bound(KeyAction::Inventory), k_c = bound(KeyAction::Character);
        const bool k_space = bound(KeyAction::Potion), k_l = bound(KeyAction::QuestBook);
        // Schnellspeichern F9 (Platz 0, QUICKSAVE) und Schnellladen F8, wie im Original (saves.md "Seen").
        const bool k_qs = bound(KeyAction::QuickSave), k_ql = bound(KeyAction::QuickLoad);
        if (manual && k_qs && !interact_->window_open()) saves_.save(0, "QUICKSAVE", session_.get(), interact_.get());
        if (manual && k_ql) begin_load(0);
        // Jetzt speichern (Auto-Save, Vorgabe F6).
        if (bound(KeyAction::SaveNow) && manual) autosave_.request_now();
        hi.key_inventory = sf_.key_i || (manual && k_i);
        hi.key_character = sf_.key_c || (manual && k_c);
        hi.key_potion = sf_.space || (manual && k_space);
        hi.key_book = sf_.key_l || (manual && k_l);
        hi.key_escape = in.key_escape && !chat_open;
        hi.dt = dt;
        hi.shift = manual && window_->key_down(VK_SHIFT);
        game_ui_->begin(nullptr, fe_->ui_scale(r_->width(), r_->height()), in);
        hud::MerchantFrame mf;
        hud::QuestBookFrame bf;
        // Karten zuerst: M, Knopf Karte, Esc; die offene Weltkarte nimmt die Eingabe (map_screens.h).
        hud::MapInput mi;
        mi.left_down = in.mouse_down;
        mi.right_down = right;
        const bool k_m = bound(KeyAction::Map);
        mi.key_m = sf_.key_m || (manual && k_m);
        mi.overview_held = sf_.tab || (manual && (window_->key_down(VK_TAB) || window_->mouse_middle()));
        // Teleportersteine (#3748): mit waypoint_map wählt die Weltkarte das Ziel statt der Liste (Hauptwelt, nie im
        // Original-Modus).
        const bool stone_map = stone_map_wanted();
        if (stone_map && !maps_.world_open()) {
            maps_.open_stones(*game_ui_, hud_, s, *interact_);
            book_.hide();
        }
        const bool map_blocked =
            s.host().cinema() || chest_play_.window().is_open() ||
            (interact_ && (interact_->trading() || interact_->smithing() || interact_->mastering() ||
                           interact_->horse_window_open() || (interact_->portal_menu().open && !stone_map)));
        // Die Reise-Karte gilt nur, solange die Liste offen ist (Tod oder Dialog schließen sie).
        if (maps_.world().travel() && !(interact_ && interact_->portal_menu().open)) maps_.world().close();
        const bool was_travel = maps_.world().travel();
        const hud::MapFrame wf = maps_.before_hud(*game_ui_, hi, mi, hud_, s, map_blocked);
        if (wf.opened) book_.hide();
        if (wf.stone >= 0) {
            log_line("Teleporterstein %d auf der Weltkarte gewählt: %s", wf.stone,
                     interact_->use_portal(wf.stone) ? "Reise" : "nicht möglich");
            maps_.world().close();
        } else if (was_travel && !maps_.world_open()) {
            interact_->close_portals();  // Esc, Kreuz oder M auf der Reise-Karte: keine Reise
        }
        hud::SmithFrame sm;
        hud::MasterFrame ms;
        hud::HorseFrame hz;
        hud::ChestFrame cf;
        chest_play_.configure(settings_.shared_chest, game::ChestGate{original_, auto_.on, net_->is_guest()}, ini_);
        if (interact_) {
            sm = smith_.before_hud(*game_ui_, hi, hud_, *interact_, s.character());
            hz = horse_.before_hud(*game_ui_, hi, *interact_, s);
            for (uint32_t id : hz.sounds)
                if (bank_) soundtrack_.sound(uint16_t(id), 1.0f, 0.0f);
            if (!hz.message.empty()) log_line("Pferd: %s", hz.message.c_str());
            for (uint32_t id : sm.sounds)
                if (bank_) soundtrack_.sound(uint16_t(id), 1.0f, 0.0f);
            if (!sm.message.empty()) log_line("Schmied: %s", sm.message.c_str());
            ms = master_.before_hud(*game_ui_, hi, {hud_, *interact_, s.character()});
            for (const uint32_t id : ms.sounds)
                if (bank_) soundtrack_.sound(uint16_t(id), 1.0f, 0.0f);
            if (!ms.message.empty()) log_line("Kampfmeister: %s", ms.message.c_str());
            mf = trade_.before_hud(*game_ui_, hi, hud_, *interact_, s.character());
            for (uint32_t id : mf.sounds)
                if (bank_) soundtrack_.sound(uint16_t(id), 1.0f, 0.0f);
            if (!mf.message.empty()) log_line("Handel: %s", mf.message.c_str());
            cf = chest_play_.before_hud(*game_ui_, hi, hud_,
                                        ChestWorld{saves_, s, *interact_, settings_.autosave_slots});
            bf = book_.before_hud(*game_ui_, hi, hud_, *interact_, s.character());
            for (uint32_t id : bf.sounds)
                if (bank_) soundtrack_.sound(uint16_t(id), 1.0f, 0.0f);
        }
        art_click = hi.right_pressed && !menu_typing;
        apply_tip_compare();
        hud_.set_night_form(s.has_combat() && s.combat().arts().night_form());
        hf = hud_.frame(*game_ui_, hi, s.character(), day_minutes);
        for (const uint32_t id : hf.sounds)
            if (bank_) soundtrack_.sound(uint16_t(id), 1.0f, 0.0f);
        hf.over_ui = hf.over_ui || mf.over_ui || bf.over_ui || wf.over_ui || sm.over_ui || ms.over_ui || hz.over_ui ||
                     cf.over_ui;
        hf.click_used = hf.click_used || mf.click_used || bf.click_used || wf.click_used || sm.click_used ||
                        hz.click_used || cf.click_used || ms.click_used;
        hf.escape_used = hf.escape_used || mf.escape_used || bf.escape_used || wf.escape_used || hz.escape_used;
        if (!hf.message.empty()) log_line("Oberfläche: %s", hf.message.c_str());
        if (hf.open_options) flow_.escape();
        if (hf.drop_held && !hf.over_ui && !interact_->blocks_world() && !s.host().cinema() &&
            !(s.has_combat() && s.combat().hero_dead()))
            throw_item(in.mouse_x, in.mouse_y);
    }

    if (running) {
        // Maus: Linksklick läuft, gehalten nach 0,4 s alle 0,1 s neu (wie -preview game); nicht über der Oberfläche.
        const bool left = in.mouse_down && in.mouse_x >= 0;
        if (left && !prev_left_) {
            press_time_ = game_time_;
            reorder_ = 0;
            attack_press_ = false;
            walk_press_ = false;
            press_on_ui_ = hf.over_ui || hf.click_used || menu_.over(in.mouse_x, in.mouse_y) ||
                           (interact_ && portal_view_.over(*interact_, float(in.mouse_x), float(in.mouse_y)));
            // Im Kinomodus nimmt die Welt keine Maus an (0x6172ED).
            if (this->manual() && s.host().cinema()) press_on_ui_ = true;
            if (!press_on_ui_) click_at(in.mouse_x, in.mouse_y);
        } else if (left && !press_on_ui_ && game_time_ - press_time_ > 0.4 &&
                   !(interact_ && (interact_->pending() != interact::ActionKind::None || interact_->blocks_world() ||
                                   interact_->trading() || interact_->smithing() || interact_->mastering()))) {
            reorder_ -= dt;
            if (reorder_ <= 0) {
                reorder_ = 0.1;
                if (attack_press_) {
                    click_at(in.mouse_x, in.mouse_y);
                } else if (!s.has_combat() ||
                           (!s.combat().hero_dead() && s.combat().hero().phase != game::HeroFight::Phase::Strike)) {
                    // Gehalten: gerade in die Richtung des Zeigers (0x4FB7E0), nicht mehr auf eine Zelle.
                    const game::WayPoint to = game::held_point(g.hero(), view_.world_x(in.mouse_x) - view_.cam_x,
                                                               view_.world_y(in.mouse_y) - view_.cam_y);
                    g.steer(to.x, to.y, gait);
                }
            }
        } else if (!left && prev_left_) {
            // Nach einem kurzen Klick befiehlt das Original beim Loslassen noch einmal, auf den Punkt, den der Zeiger
            // dann meint (gemessen, S8); eine gehaltene Taste endet dagegen mit dem Loslassen.
            if (walk_press_ && game_time_ - press_time_ <= 0.4 && in.mouse_x >= 0 && !hf.over_ui)
                click_at(in.mouse_x, in.mouse_y);
            else
                g.release();
        }
        prev_left_ = left;
        if (s.has_combat()) s.combat().set_held(left && attack_press_ && !press_on_ui_);
        // Kunstplätze (Vorgabe 6 bis 0, wie im Original); mit Quick cast wirkt die Taste die Kunst gleich.
        if (this->manual() && !chat_used && !net_->chat_open() && !menu_typing)
            for (int i = 0; i < 5 && s.has_character(); ++i)
                if (bound(KeyAction(int(KeyAction::Art1) + i)) && i < game::art_slot_count(s.character())) {
                    s.character().art_bar().selected = i;
                    art_click = art_click || (settings_.quick_cast && !original_);
                }
        // Rechte Taste: die gewählte Kampfkunst auf die Kreatur unter dem Zeiger und den Punkt (game/arts.h).
        if (art_click && s.has_combat() && !hf.over_ui && !hf.click_used && in.mouse_x >= 0 &&
            !(interact_ &&
              (interact_->blocks_world() || interact_->trading() || interact_->smithing() || interact_->mastering()))) {
            const uint32_t foe = combat_view_.pick(s, actors_->hits(), view_, float(in.mouse_x), float(in.mouse_y));
            game::CellPos c;
            double x = g.hero().x, y = g.hero().y;
            if (game::screen_to_cell(s.terrain(), view_, in.mouse_x, in.mouse_y, g.hero().floor, c)) {
                x = game::cell_center_units(c.x);
                y = game::cell_center_units(c.y);
            }
            const game::ArtOrder o = s.combat().arts().order(foe, x, y, g.hero().floor);
            log_line("Kampfkunst auf %u: %s", foe, game::art_order_name(o));
        }
        const bool manual = this->manual();
        if (manual && !chat_used && !net_->chat_open() && !menu_typing) {
            if (keys_.edge(*window_, VK_PRIOR)) view_.zoom = (std::min)(4.0, view_.zoom * 1.25);
            if (keys_.edge(*window_, VK_NEXT)) view_.zoom = (std::max)(0.25, view_.zoom / 1.25);
            if (window_->key_down(VK_HOME)) view_.zoom = zoom_base_;
            if (key_active(keys_now(), KeyAction::Follow, settings_.menu_key,
                           [this](int vk) { return window_->key_down(vk); }))
                follow_ = true;
            // Das eigene Pferd rufen, besteigen oder absteigen (Knopf der Bildnisspalte im Original, Vorgabe H).
            if (bound(KeyAction::Horse) && interact_ && interact_->horse_key()) log_line("Pferdetaste");
        }
        if (sf_.key_h && interact_ && interact_->horse_key()) log_line("Pferdetaste");
        if (in.key_escape && !chat_used) {
            if (menu_typing)
                menu_.back();  // bricht eine Eingabe oder den Tastenfang ab, sonst schließt es
            else if (interact_ && interact_->portal_menu().open)
                interact_->close_portals();
            else if (!hf.escape_used)
                flow_.escape();  // Esc schließt erst die Fenster der Oberfläche, dann das Esc-Menü
            esc_used = true;
        }
        // Enter: erster Knopf des Dialogfensters bzw. Fenster ohne Knöpfe schließen (vermutet, OpenSacred: zwei
        // Methoden des Fensters führen den ersten oder zweiten Knopf aus).
        if (interact_ && interact_->window_open() && in.key_enter && !chat_used && !net_->chat_open() && !menu_typing)
            interact_->choose(0);
        game_time_ += dt;
        cache_time_ += dt;
        const Clock tu;
        // Die Weltkarte hält ein Spiel allein an (0x6C7BB0).
        const bool map_pause = maps_.world_open() && !net_->in_session();
        const bool menu_pause = menu_.is_open() && !net_->in_session();
        s.shake().set_enabled(settings_.opt.screen_quake != 0);
        s.shake().update(dt);  // before the session: what it sends now starts at its full height
        if (!map_pause && !menu_pause && (!interact_ || !interact_->paused())) s.update(dt);
        if (!map_pause && !menu_pause && interact_) interact_->update(dt);
        t_update_ += tu.seconds() * 1000.0;
        if (s.has_combat()) {
            const std::vector<game::CombatEvent> events = s.combat().take_events();
            soundtrack_.combat(events);
            combat_view_.play(s, events, view_, soundtrack_, bank_.get());
            combat_view_.play(s, net_->forms().take_sounds(), view_, soundtrack_, bank_.get());
            combat_view_.loops(s, soundtrack_, bank_.get());
        }
        for (const game::MusicRequest& m : s.host().take_music()) soundtrack_.request(m);
        const flow::FoeSurvey foes = flow::survey_foes(s);
        soundtrack_.update(dt,
                           s.store().archive().find(g.hero().cell_x() / kSectorCells, g.hero().cell_y() / kSectorCells),
                           {int(day_minutes) % game::kMinutesPerDay, foes});
        // PlaySound: eine Zeile zur Zeit, die neue löst die alte ab, das Schließen des Fensters beendet sie (0x693FB0).
        uint32_t line = 0;
        for (const std::string& snd : s.host().take_sounds())
            if (const uint32_t id = script_sound_id(snd)) line = id;
        const bool talking = interact_ && interact_->window_open();
        if (script_voice_ && (line || (script_talk_ && !talking))) {
            soundtrack_.stop(script_voice_);
            script_voice_ = 0;
        }
        script_talk_ = talking;
        if (line && bank_) script_voice_ = soundtrack_.sound(line, 1.0f);
        // AutoSave (121): in den ersten freien Platz, benannt nach dem Text des Auftrags. Nicht unter dem Autopiloten,
        // dessen Route die Zeilen des Speicherfensters zählt.
        for (const game::AutoSaveRequest& a : s.host().take_autosaves())
            if (settings_.opt.autosave && !pilot_ && !jumped_ && !net_->in_session() && interact_)
                saves_.save(
                    -1,
                    a.key.empty() ? s.data().texts.text_by_number(uint32_t(a.number)) : interact_->display_text(a.key),
                    &s, interact_.get());
        autosave_frame(dt, foes);
        achievements_frame(dt);
        // Partikel der Skripte (Befehl 99) und das Wetter des Sektors, den die Kamera zeigt (#3713).
        for (const uint32_t id : scene::emit_script_particles(particles_, s, s.host().take_particles()))
            if (bank_) soundtrack_.sound(id, 1.0f);
        for (const game::ArtFx& e : net_->forms().take_fx())
            if (e.floor == g.hero().floor) art_fx_.apply(particles_, e);
        art_fx_.update(particles_, s, dt, net_->forms().visuals());
        particles_.update(dt);
        gun_fx_.update(dt);
        gun_fx_.take(s, *actor_models_);
        for (const uint32_t id : forge_fx_.update(s))
            if (bank_) soundtrack_.sound(id, 1.0f);
        if (s.shake().take_rumble() && bank_) soundtrack_.sound(game::ScreenShake::kRumble, 1.0f);
        if (!map_pause) {
            // Der Sektor, den die Kamera zeigt (0x625290 nimmt den der Ansicht): folgt sie dem Helden, ist es seiner,
            // sonst der Punkt der freien Kamera auf Höhe 0 (eigene Festlegung).
            double cux = g.hero().x, cuy = g.hero().y;
            if (!follow_ || s.host().focus_creature()) game::px_to_units(view_.cam_x, view_.cam_y, cux, cuy);
            const int hx = (std::max)(0, game::unit_to_cell(cux)) / kSectorCells;
            const int hy = (std::max)(0, game::unit_to_cell(cuy)) / kSectorCells;
            if (const game::SectorData* sd = s.store().peek(hx, hy)) {
                if (weather_.sector() != hy * 100 + hx) {
                    weather_.enter_sector(hy * 100 + hx, sd->ls.sector.weather, sd->ls.sector.dungeon);
                    s.shake().end_quake();
                }
            }
            weather_.update(dt);
            weather_dt_ += dt;
            if (bank_) rain_voice_ = soundtrack_.loop_sound(rain_voice_, 205, weather_.rain_volume() * 0.8f);
        }
        // Kinobalken: 30 Bildzeilen je Sekunde bis 64, danach ebenso zurück (0x758ED0).
        cinema_bars_ = std::clamp(cinema_bars_ + float(s.host().cinema() ? 30.0 : -30.0) * float(dt), 0.0f, 64.0f);
        const std::vector<int> films = s.host().take_movies();
        const bool skip = jumped_ && game_time_ < 5.0;  // the opening film of a new game a jump started
        if (!films.empty() && !skip)
            flow_.game_movies(films);
        else if (s.host().take_leave_game())
            flow_.main_menu();  // InfoPlayer 6 after the end film: the credits follow from the main menu (Extras)
    }

    const game::Hero& hero = g.hero();
    const double foot_x = game::units_to_px_x(hero.x, hero.y), foot_y = game::units_to_px_y(hero.x, hero.y);
    if (follow_) {
        view_.cam_x = foot_x;
        view_.cam_y = foot_y - (g.hero_height() + 50.0) * game::kModelPixels * game::kViewCos;
        if (original_) {  // Kamera wie das Original (game/coords.h OriginalCamera)
            original_camera_.follow(hero.x, hero.y, g.hero_height());
            view_.cam_x = original_camera_.x;
            view_.cam_y = original_camera_.y;
        }
        if (const game::Creature* f = s.host().focus_creature()) {  // SetFocus: die Kamera bei einer Kreatur
            view_.cam_x = game::units_to_px_x(f->x, f->y);
            view_.cam_y = game::units_to_px_y(f->x, f->y) -
                          (s.terrain().stand_height(f->x, f->y, f->floor) + 50.0) * game::kModelPixels * game::kViewCos;
        }
        const game::ScreenShake::Offset shake = s.shake().offset();
        view_.cam_x += shake.x;
        view_.cam_y += shake.y;
    }
    if (trace_.on())
        trace_.frame(s, trace_ms_, s.has_combat() ? s.combat().hero_pose().weapon_class : 0, view_.cam_x, view_.cam_y);
    net_->world_frame(s, interact_.get(), now_, dt);
    if (!draw_) return;  // Zeitraffer
    std::vector<scene::SceneObject> objects;
    const Clock tc;
    actor_models_->begin_frame(cache_time_);
    lookup_->trim(kTextureCacheBytes);
    item_pictures_->trim(*r_, kItemPictureBytes);
    const scene::GunFx::Art gun_art{*r_, view_, *pages_, *lookup_};
    gun_fx_.add_craters(gun_art, objects);  // before the figures
    actors_->collect(view_, cache_time_, objects);
    net_->game_frame(s, now_, cache_time_, dt, view_, objects);
    scene_->pump(view_);
    t_collect_ += tc.seconds() * 1000.0;
    Image capture;
    const bool want_picture = saves_.picture().wants(now_);
    if (want_picture) r_->set_raster(true);
    if (begin_ui_frame()) {
        const Clock tr;
        scene_->render(view_, game_time_, objects);
        // Nacht und Verliesdunkel mit den Lichtquellen: einmal über die fertige Welt; alles Spätere (Namen,
        // Schadenszahlen, Oberfläche, Menüs) bleibt hell.
        // Regen, Schnee und der Rauch der Skripte liegen vor dem Licht und werden mit der Welt dunkel; die Funken der
        // Skripte und der Nebel kommen danach (#3713, docs/module-game.md "Wetter" und "Partikel").
        const int minute_of_day = int(day_minutes) % game::kMinutesPerDay;
        if (weather_view_) {
            weather_view_->draw_precipitation(*r_, view_, weather_, minute_of_day, weather_dt_);
            weather_dt_ = 0;
        }
        particles_.draw(*r_, view_, *pages_, *lookup_, true);
        std::vector<scene::LightSource> lights = scene_->lights();
        forge_fx_.add_lights(lights);
        const scene::WorldLight light = scene::world_light(view_, s, lights, minute_of_day);
        scene::draw_world_light(*r_, view_, light);
        particles_.draw(*r_, view_, *pages_, *lookup_, false);
        forge_fx_.draw({*r_, *actor_models_, view_, cache_time_, *pages_, *lookup_});
        gun_fx_.draw(gun_art, light);
        if (weather_view_) weather_view_->draw_fog(*r_, view_, weather_, minute_of_day, game_time_);
        t_render_ += tr.seconds() * 1000.0;
        r_->set_filter(TextureFilter::Linear);
        net_->draw_overlay(*r_, *game_ui_, fe_->ui_scale(r_->width(), r_->height()), s, view_, now_);
        if (s.has_combat()) {  // Schadenszahlen über den Köpfen, unter der Oberfläche
            game_ui_->begin(r_.get(), fe_->ui_scale(r_->width(), r_->height()), in);
            r_->set_filter(TextureFilter::Linear);
            combat_view_.draw(*game_ui_, s, view_);
        }
        // Schilder und Zeichen gehören zur Welt und liegen unter der Oberfläche.
        if (interact_ && flow_.state() == State::Playing) {
            Ui& ui = *game_ui_;
            ui.begin(r_.get(), fe_->ui_scale(r_->width(), r_->height()), in);
            r_->set_filter(TextureFilter::Linear);
            if (in.mouse_x >= 0 && !interact_->window_open() && !hf.over_ui) {
                game::CellPos hc;
                const bool hc_ok = game::screen_to_cell(s.terrain(), view_, in.mouse_x, in.mouse_y, g.hero().floor, hc);
                const uint32_t foe = combat_view_.pick_drawn(s, actors_->hits(), in.mouse_x, in.mouse_y);
                if (foe && s.has_combat()) s.combat().hover_ring(foe);
                hover_ = interact_view_.pick(*interact_, s, actors_->hits(), in.mouse_x, in.mouse_y,
                                             hc_ok ? &hc : nullptr, foe, manual() && window_->key_down(VK_MENU));
            } else {
                hover_ = InteractHover();
            }
            apply_loot_filter();
            interact_view_.world(ui, *interact_, s, view_, actors_->hits(), hover_, in);
        }
        // Spieloberfläche über der Welt, unter den Dialogfenstern der Interaktion.
        if (s.has_character()) {
            game_ui_->begin(r_.get(), fe_->ui_scale(r_->width(), r_->height()), in);
            r_->set_filter(TextureFilter::Linear);
            double gx = 0, gy = 0;  // Kompass: Ziel der neuesten Hauptquest
            if (interact_ && interact_->compass_target(gx, gy))
                hud_.set_compass(gx - hero.x, gy - hero.y);
            else
                hud_.set_compass(0, 0);
            maps_.set_compass(hud_, s, interact_.get());
            if (interact_) trade_.window().draw(*game_ui_, s.character(), interact_->trade().stock);
            if (interact_) smith_.draw(*game_ui_, *interact_, s.character());
            if (interact_) master_.draw(*game_ui_, *interact_, s.character());
            if (interact_) horse_.draw(*game_ui_, *interact_, s);
            chest_play_.window().draw(*game_ui_, s.character(), chest_play_.chest());
            if (cinema_bars_ <= 0) hud_.draw(*game_ui_, s.character(), day_minutes);
            if (interact_) trade_.window().draw_overlay(*game_ui_, s.character(), interact_->trade().stock);
            if (interact_ && cinema_bars_ <= 0) smith_.draw_overlay(*game_ui_, hud_, *interact_, s.character());
            if (interact_ && cinema_bars_ <= 0) master_.draw_overlay(*game_ui_, hud_, *interact_, s.character());
            chest_play_.window().draw_overlay(*game_ui_, s.character(), chest_play_.chest());
        }
        if (cinema_bars_ > 0) {
            const float w = float(r_->width()), h = cinema_bars_ * float(r_->height()) / 768.0f;
            r_->fill_rect(RectF{0, 0, w, h}, 0xff000000u);
            r_->fill_rect(RectF{0, float(r_->height()) - h, w, h}, 0xff000000u);
        }
        if (interact_ && flow_.state() == State::Playing) {
            Ui& ui = *game_ui_;
            ui.begin(r_.get(), fe_->ui_scale(r_->width(), r_->height()), in);
            r_->set_filter(TextureFilter::Linear);
            UiInput below = in;
            if (menu_.is_open()) below = UiInput(), below.mouse_x = in.mouse_x, below.mouse_y = in.mouse_y;
            portal_view_.frame(ui, *interact_, s, view_, below);
            interact_view_.frame(ui, *interact_, s, actors_->hits(), below);
            if (hud_images_ && !menu_.is_open() && !interact_->window_open())
                draw_ground_tip(ui, *hud_images_, ground_compare_lines(*interact_, hover_, s, tip_compare_), in);
            if (menu_.is_open()) {
                draw_menu(ui, in, menu_keys);
            }
            achievements_.draw(ui, dt);
        }
        // Übersichtskarte über der Oberfläche, unter dem Questbuch.
        if (s.has_character() && flow_.state() == State::Playing && cinema_bars_ <= 0 &&
            !(interact_ && interact_->window_open())) {
            game_ui_->begin(r_.get(), fe_->ui_scale(r_->width(), r_->height()), in);
            maps_.draw_overview(*game_ui_, s, interact_.get(), day_minutes, settings_.opt.map_alpha,
                                settings_.opt.explore_map != 0);
            if (settings_.minimap && !original_ && !hud_.any_window_open() && !book_.is_open())
                maps_.draw_minimap(*game_ui_, s, interact_.get(), {day_minutes, settings_.opt.explore_map != 0});
        }
        // Questbuch über den Zeichen der Welt; solange ein Dialogfenster offen ist, ruht es dahinter.
        if (s.has_character() && !(interact_ && interact_->window_open())) {
            game_ui_->begin(r_.get(), fe_->ui_scale(r_->width(), r_->height()), in);
            book_.draw(*game_ui_, s.character());
            maps_.draw_world(*game_ui_, s, interact_.get(), day_minutes);
        }
        saves_.picture().begin_frame(
            flow_.state());  // vor den Menüs: sie können noch in diesem Bild ins Spiel schalten
        if (flow_.state() == State::GameMenu) {
            // Menü im Spiel nach menus.md "The menu over a game (Esc)": Fenster mit fünf Zeilen; Optionen und Fenster
            // der Spielstände öffnen als eigene Bildschirme über dem Spiel, danach geht es zum Menü bzw. ins Spiel
            // zurück.
            const UiInput menu_in = esc_used ? UiInput() : in;
            if (esc_sub_ == 0) {
                fe_->frame_esc_menu(r_.get(), r_->width(), r_->height(), menu_in, !interact_->window_open());
            } else {
                fe_->frame(r_.get(), r_->width(), r_->height(), in);
                if (fe_->screen() == Screen::Main) {
                    if (esc_sub_ == 2)
                        flow_.resume();  // Zurück und Speichern schließen das Fenster, das Spiel geht weiter
                    esc_sub_ = 0;
                }
            }
        } else {
            esc_sub_ = 0;
        }
        if (s.has_character()) {
            game_ui_->begin(r_.get(), fe_->ui_scale(r_->width(), r_->height()), in);
            // Beim Verkaufsangebot ist der Zeiger leer, bis die Rückfrage beantwortet ist.
            // Ein Upgrade des Schmieds zeigt er selbst am Zeiger.
            if (!maps_.draw_cursor(*game_ui_, in.mouse_x, in.mouse_y) &&
                !(interact_ && smith_.holding_upgrade(*interact_)))
                hud_.draw_cursor(*game_ui_, trade_.window().offering() ? nullptr : &s.character(), in.mouse_x,
                                 in.mouse_y);
        }
        draw_overlay(in);
        const Clock tp;
        r_->end_frame(shots_.empty() && !want_picture && !rec_due_ ? nullptr : &capture);
        if (want_picture) saves_.picture().take(now_, capture);
        t_present_ += tp.seconds() * 1000.0;
        if (!shots_.empty() && !capture.empty())
            log_line("Bild im Spiel: Zelle %d,%d Ebene %d, Zoom %.2f, %d Kreaturen und %d Objekte gezeichnet",
                     hero.cell_x(), hero.cell_y(), hero.floor, view_.zoom, actors_->stats().creatures,
                     actors_->stats().objects);
        save_shots(capture);
        handle_frontend_events();  // nach end_frame: Anzeigeänderungen gehen nicht mitten im Bild
    } else {
        menu_without_frame(in, menu_keys);
    }
}

// Die eine Stelle für Sprünge (docs/architecture.md "Time and jumps"): jeder Wechsel der Szene kommt hier als Auftrag
// des Ablaufs vorbei, auch Laden und das Ende oder Überspringen eines Films. Wer eine eigene Position führt (Ton,
// Bild für den Spielstand), richtet sich hier neu aus.
void GameShell::handle_requests() {
    std::vector<FlowRequest> requests = flow_.take_requests();
    for (size_t i = 0; i < requests.size(); ++i) {
        const FlowRequest rq = requests[i];
        soundtrack_.follow(rq);
        switch (rq.kind) {
            case FlowRequest::Kind::PlayMovies:
                start_movies(rq.cues);
                break;
            case FlowRequest::Kind::StartLoading: {
                leave_game();
                saves_.picture().forget();
                saves_.leave_session();
                game::SessionConfig cfg;
                cfg.hero = rq.hero;
                cfg.exe_path_search = original_;  // Original-Modus: Wegsuche der Exe (S8)
                cfg.sync_sectors = auto_.on;
                if (auto_.on) cfg.seed = auto_.seed;
                cfg.hero_speed = cheats_.speed;
                if (saves_.pending()) cfg.seed = saves_.pending_seed();
                // loadgame.bmp nur beim Laden aus dem Spiel (0x61BB89); aus dem Hauptmenü zeigt das Original
                // loading0.bmp.
                fe_->set_loading_image(saves_.pending() && load_from_game_ ? 2 : 0);
                fe_->new_game_session();
                session_ = std::make_unique<game::GameSession>(vfs_, cfg);
                achievements_.attach(*session_, vfs_, ini_);
                // Lua-Skripte der Mods; der Original-Modus lädt keine (Zufall je Mod aus dem Startwert der Sitzung).
                if (!original_) mod_scripts_ = ModScripts::load(vfs_.mods(), cfg.seed);
                interact_ = std::make_unique<interact::Interaction>(*session_);  // vor dem Laden: sieht das Startskript
                item_sink_ = std::make_unique<hud::HeroItemSink>(*session_);
                interact_->set_sink(item_sink_.get());
                if (fe_->screen() != Screen::Loading) fe_->open(Screen::Loading);
                fe_->set_loading_progress(0);
                break;
            }
            case FlowRequest::Kind::EnterGame:
                log_line("Sitzung: Spiel läuft");
                start_events();
                if (mod_scripts_) mod_scripts_->game_start();
                break;
            case FlowRequest::Kind::LeaveGame:
                leave_game();
                net_->leave(now_);
                fe_->open(Screen::Main);
                fe_->request_music();  // im Hauptmenü läuft immer die Menümusik (menus.md "The sound")
                break;
            case FlowRequest::Kind::Quit:
                quit_ = true;
                break;
        }
        // Aufträge, die beim Ausführen entstehen (Filme übersprungen), gehören noch zu diesem Sprung: sonst liefe erst
        // ein Spielbild, und dessen Jingle ginge im Sprung verloren.
        for (FlowRequest& more : flow_.take_requests()) requests.push_back(std::move(more));
    }
    // Zeitraffer: solange gespielt wird, läuft die Logik schneller als die Tonkarte. Die Aufnahme holt den Ton je
    // Videobild selbst, dort bleibt er an.
    soundtrack_.set_fast(turbo_ > 1 && !rec_ && flow_.state() == State::Playing);
}

bool GameShell::locate(const flow::ScriptStep& s, float& x, float& y) {
    const UiScale us = fe_->ui_scale(r_->width(), r_->height());
    auto center = [&](const RectF& v) {
        const RectF p = us.place(v);
        x = p.x + p.w * 0.5f;
        y = p.y + p.h * 0.5f;
        return true;
    };
    switch (s.kind) {
        case flow::ScriptStep::Kind::VClick:
            return center(RectF{float(s.v[0]), float(s.v[1]), 0, 0});
        case flow::ScriptStep::Kind::Hero: {
            const std::vector<FigureDef>& figs = fe_->figures();
            const int i = int(s.v[0]);
            if (i < 0 || size_t(i) >= figs.size()) return false;
            return center(figs[size_t(i)].window);
        }
        case flow::ScriptStep::Kind::Cell: {
            if (!session_ || !session_->loaded()) return false;
            double px = 0, py = 0;
            game::cell_to_screen(session_->terrain(), view_, int(s.v[0]), int(s.v[1]), session_->game().hero().floor,
                                 px, py);
            x = float(px);
            y = float(py);
            return true;
        }
        case flow::ScriptStep::Kind::Target: {
            const std::string& t = s.text;
            if (t.compare(0, 4, "hud:") == 0) {
                if (!session_ || !session_->loaded() || !session_->has_character()) return false;
                const game::HeroCharacter& h = session_->character();
                return book_.target(t.substr(4), us, x, y) || hud::SmithWindow::target(t.substr(4), us, x, y) ||
                       hud::MasterWindow::target(t.substr(4), us, x, y) ||
                       hud::HorseWindow::target(t.substr(4), us, x, y) ||
                       hud::MerchantWindow::target(t.substr(4), us, x, y) ||
                       hud::SharedChestWindow::target(t.substr(4), us, x, y) ||
                       hud::HorseWindow::target(t.substr(4), us, x, y) ||
                       hud::WorldMapWindow::target(t.substr(4), us, x, y) ||
                       hud::Hud::target(t.substr(4), us, h.hero_class(), h.level(), x, y);
            }
            if (t.compare(0, 5, "hero:") == 0) {
                flow::ScriptStep h;
                h.kind = flow::ScriptStep::Kind::Hero;
                h.v[0] = std::atoi(t.c_str() + 5);
                return locate(h, x, y);
            }
            if (t == "options:cancel") return center(Frontend::options_cancel_rect());
            if (t == "esc:save") return center(RectF{380, 284 + 8 + 36 * 1.0f, 264, 32});
            if (t.compare(0, 10, "saves:row:") == 0)
                return center(Frontend::saves_group_rect(std::atoi(t.c_str() + 10)));
            if (t == "saves:save") return center(Frontend::saves_save_rect());
            if (t == "saves:load") return center(Frontend::saves_load_rect());
            if (t == "start") return center(Frontend::hero_start_rect());
            if (t == "back") return center(Frontend::hero_back_rect());
            // Menü im Spiel (menus.md): Zeilen bei 8, 44, 80, 116, 152 im Fenster (380, 284), je 264 x 32.
            if (t == "resume") return center(RectF{380, 284 + 8 + 36 * 4.0f, 264, 32});
            if (t == "menu" || t == "quit") return center(RectF{380, 284 + 8 + 36 * 3.0f, 264, 32});
            if (t == "yes") return center(Frontend::quit_ok_rect());
            if (t == "refresh") return center(Frontend::mp_refresh_rect());
            if (t == "join") return center(Frontend::mp_join_rect());
            if (t == "create") return center(Frontend::mp_create_rect());
            if (t == "direct") return center(Frontend::mp_direct_rect());
            if (t == "ok") return center(Frontend::mp_panel_ok_rect());
            if (t == "cancel") return center(Frontend::mp_panel_cancel_rect());
            if (t == "credits") {
                const std::vector<MenuEntry>& ex = fe_->menu_entries(Screen::Extras);
                return !ex.empty() && center(Frontend::menu_entry_rect(ex[0]));
            }
            const std::vector<MenuEntry>& m = fe_->menu_entries(Screen::Main);
            size_t i = 99;
            if (t == "campaign")
                i = 0;
            else if (t == "underworld")
                i = 1;
            else if (t == "multiplayer")
                i = 2;
            else if (t == "options")
                i = 3;
            else if (t == "load")
                i = 4;
            else if (t == "extras")
                i = 5;
            else if (t == "exit")
                i = 6;
            if (i >= m.size()) return false;
            return center(Frontend::menu_entry_rect(m[i]));
        }
        default:
            return false;
    }
}

void GameShell::save_shots(const Image& capture) {
    for (const std::string& p : shots_) {
        if (capture.empty()) {
            log_line("Bild %s ließ sich nicht auslesen", p.c_str());
            continue;
        }
        save_bmp(p, capture);
        log_line("Bild gespeichert: %s (%dx%d, Zustand %s)", p.c_str(), capture.width, capture.height,
                 flow::state_name(flow_.state()));
    }
    shots_.clear();
    if (rec_due_) rec_->frame(capture, dev_ ? &dev_->mixer() : nullptr);
}

void GameShell::open_autopilot() {
    ShellParts p;
    p.flow = &flow_;
    p.session = &session_;
    p.interaction = &interact_;
    p.view = &view_;
    p.actors = &actors_;
    p.renderer = &r_;
    p.interact_view = &interact_view_;
    p.combat_view = &combat_view_;
    p.hud = &hud_;
    p.target = [this](const std::string& name, float& x, float& y) {
        if (!fe_) return false;
        flow::ScriptStep s;
        s.kind = flow::ScriptStep::Kind::Target;
        s.text = name;
        return locate(s, x, y);
    };
    p.over_pages = [this](float x, float y) {
        return fe_ && hud_.over_pages(fe_->ui_scale(r_->width(), r_->height()), x, y);
    };
    p.over_bar = [this](float x, float y) {
        return fe_ && hud_.over_bar(fe_->ui_scale(r_->width(), r_->height()), x, y);
    };
    pilot_ = std::make_unique<AutopilotHost>(auto_, std::move(p));
    saves_.set_dir(pilot_->save_dir());
}

void GameShell::apply_performance_settings() {
    perf_.set_level(settings_.performance_display);
    perf_.set_corner(settings_.performance_corner);
}

void GameShell::open_performance_display() {
    PerformanceRun run;
    run.autopilot = auto_.on || rec_;
    run.background = background_mode();
    run.shot = !opt_.shot_path.empty();
    run.script = script_ != nullptr;
    run.test = std::getenv("SACRED_PERF_TEST") != nullptr;
    perf_.set_allowed(performance_display_allowed(run));
    apply_performance_settings();
    r_->set_overlay(&perf_);
    net_->set_performance(&perf_);
}

void GameShell::performance_key() {
    // Its own edge, watched in every frame, with or without Ctrl: F11 alone stays whatever it is bound to.
    const bool down = window_->key_down(re::perf::kKey);
    const bool pressed = down && !perf_key_was_down_;
    perf_key_was_down_ = down;
    if (!pressed || !perf_.key(re::perf::kKey, window_->key_down(VK_CONTROL))) return;
    keys_.edge(*window_, re::perf::kKey);  // used up: whatever else is bound to F11 sees no press
    UiSettings s = fe_->settings();
    s.performance_display = perf_.level();
    apply_menu_settings(s);
    if (menu_.is_open()) menu_.load(s);
}

void GameShell::draw_overlay(const UiInput& in) {
    if (!pilot_ || !(auto_.showcase || rec_)) return;
    game_ui_->begin(r_.get(), fe_->ui_scale(r_->width(), r_->height()), in);
    r_->set_filter(TextureFilter::Linear);
    pilot_->draw_overlay(*game_ui_, tempo_.speed());
}

void GameShell::log_fps(double now, double frame_ms) {
    if (++total_frames_ <= 10) {
        window_start_ = now;
        return;
    }
    ++frames_;
    sum_ms_ += frame_ms;
    worst_ = (std::max)(worst_, frame_ms);
    if (now - window_start_ < 2.0) return;
    const double fps = frames_ / (now - window_start_);
    const scene::SceneStats& st = scene_->stats();
    const scene::ActorSceneStats& as = actors_->stats();
    const scene::ActorModelStats& ms = actor_models_->stats();
    const game::Hero& h = session_->game().hero();
    log_line(
        "Bilder/s %.1f (mittel %.2f ms, längste %.1f ms), %dx%d Zoom %.2f, Zelle %d,%d Ebene %d, Kreaturen %d "
        "gezeichnet von %zu, Objekte %d, Modelle %zu (%.1f MB, %llu geladen, %llu verschoben, %llu freigegeben), "
        "entpackte Texturen %.1f MB, Gegenstandsbilder %.1f MB, Sektoren %zu, Sprites %d; je Bild Spiel %.2f ms, "
        "Sammeln %.2f ms, Zeichnen %.2f ms, Ausgabe %.2f ms",
        fps, sum_ms_ / frames_, worst_, view_.width, view_.height, view_.zoom, h.cell_x(), h.cell_y(), h.floor,
        as.creatures, session_->population().living_creatures(), as.objects, ms.resident, ms.bytes / 1048576.0,
        static_cast<unsigned long long>(ms.loads), static_cast<unsigned long long>(ms.deferred),
        static_cast<unsigned long long>(ms.evictions), lookup_->cached_bytes() / 1048576.0,
        item_pictures_->cached_bytes() / 1048576.0, session_->store().size(), st.sprites, t_update_ / frames_,
        t_collect_ / frames_, t_render_ / frames_, t_present_ / frames_);
    t_update_ = t_collect_ = t_render_ = t_present_ = 0;
    char title[200];
    std::snprintf(title, sizeof(title), "Sacred Gold (re-sacredgold), %s, %.0f Bilder/s, Zelle %d,%d", r_->name(), fps,
                  h.cell_x(), h.cell_y());
    window_->set_title(title);
    frames_ = 0;
    sum_ms_ = 0;
    worst_ = 0;
    window_start_ = now;
}

int GameShell::run() {
    auto_ = autopilot_options();
    if (auto_.on) open_autopilot();  // zuerst: sein Log nimmt alles auf
    if (!auto_.record.empty()) rec_ = std::make_unique<Recorder>(auto_.record, auto_.record_tempo);
    open_window();
    // Mit dem GDI-Rückfall (Bildschirm aus oder gesperrt) dauert die Aufnahme Stunden (2 Bilder/s in 1920x1080).
    if (rec_ && std::string(r_->name()) != "Direct3D 9")
        throw std::runtime_error("Aufnahme braucht Direct3D 9 (Bildschirm an und entsperrt)");
    open_frontend();
    if (pilot_) saves_.set_original_dir(pilot_->no_originals_dir());
    open_audio();
    net_ = std::make_unique<NetPlay>(vfs_, settings_);
    if (const char* sc = arg_value("-script")) {
        std::string text = sc;
        if (text.size() > 1 && text[0] == '@') {
            const std::vector<uint8_t> file = read_file(text.substr(1));
            text = flow::script_from_lines(std::string(file.begin(), file.end()));
        }
        script_ = std::make_unique<flow::ScriptPlayer>(flow::parse_script(text));
        log_line("Sitzung: Testskript mit %zu Schritten", script_->size());
    }
    script_input_ = arg_flag("-script-input");
    open_performance_display();
    if (const char* t = arg_value("-turbo")) turbo_ = (std::max)(1, std::atoi(t));
    start_tp_ = arg_value("-tp");
    start_wear_ = arg_value("-wear");
    weather_arg_ = arg_value("-weather");
    if (const char* d = arg_value("-daytime")) {
        int h = 0, m = 0;
        if (std::sscanf(d, "%d:%d", &h, &m) == 2 && h >= 0 && h < 24 && m >= 0 && m < 60) day_start_ = h * 60 + m;
    }
    // Kopflos nur jedes 30. Bild und wo er hinsieht; die Aufnahme dazu jedes Videobild.
    if (auto_.on) turbo_ = auto_.showcase ? 1 : 30;
    init_menu();
    const bool fixed = auto_.on || turbo_ > 1 || (script_ && !arg_flag("-realtime"));
    tempo_ = flow::ShowcaseTempo(auto_.speed, auto_.sound);
    if (auto_.showcase && arg_flag("-showcase-sound") && !auto_.sound)
        log_line("Schaufenster: Ton nur bei Tempo 1, dieser Lauf bleibt stumm");
    flow_.start(!arg_flag("-no-logos"));
    // -class: gleich ins Spiel (ohne Menü), -uw: Unterwelt-Feldzug.
    const bool host_arg = arg_flag("-host");
    const char* join_arg = arg_value("-join");
    if (const char* cls = (host_arg || join_arg) ? nullptr : arg_value("-class")) {
        flow_.take_requests();
        flow_.start(false);
        game::HeroChoice h;
        h.hero_class = uint32_t(std::atoi(cls));
        h.underworld = arg_flag("-uw");
        flow_.start_game(h);
    }
    // Mehrspieler ohne Menü: -host [-session NAME] [-max-players N] oder -join HOST:PORT, Held mit -class (Vorgabe
    // Seraphim), -uw, -difficulty.
    if (host_arg || join_arg) {
        flow_.take_requests();
        flow_.start(false);
        game::HeroChoice h;
        h.hero_class = arg_value("-class") ? uint32_t(std::atoi(arg_value("-class"))) : 1u;
        h.underworld = arg_flag("-uw");
        h.difficulty = arg_value("-difficulty") ? std::atoi(arg_value("-difficulty")) : 0;
        MultiplayerChoice c;
        c.mode = host_arg ? MultiplayerChoice::Mode::Host : MultiplayerChoice::Mode::Join;
        c.address = join_arg ? join_arg : "";
        c.session_name = arg_value("-session") ? arg_value("-session") : "Sacred";
        c.max_players = arg_value("-max-players") ? std::atoi(arg_value("-max-players")) : net::kDefaultMaxPlayers;
        c.player_name = net_->player_name();
        now_ = 0;
        start_multiplayer(h, c);
    }
    const std::string from_slot = std::to_string(kFromSlot);
    const char* load = pilot_ && !auto_.from.empty() ? from_slot.c_str() : arg_value("-load");
    if (const char* slot = (host_arg || join_arg) ? nullptr : load) {
        flow_.take_requests();
        flow_.start(false);
        begin_load(std::atoi(slot));
    }
    handle_requests();

    Clock clock;
    double last = 0, flow_ms = 0;
    bool shot_done = false;
    while (!quit_ && window_->pump_messages()) {
        // Aufnahme: ohne Direct3D-Gerät (Bildschirm aus, gesperrt) anhalten, sonst fehlen Bilder und der Autopilot
        // hängt.
        if (rec_ && !r_->ready()) {
            sleep_ms(200);
            continue;
        }
        const double now = clock.seconds();
        now_ = now;
        net_->update(now);
        const double dt = flow::frame_dt(now, last, fixed);
        const double frame_ms = (now - last) * 1000.0;
        last = now;
        flow_ms += dt * 1000.0;
        if (opt_.quit_after > 0 && (fixed ? flow_ms / 1000.0 : now) > opt_.quit_after) break;
        if (auto_.on) {
            window_->take_fullscreen_toggle();  // Alt+Enter wirkungslos
        } else if (display_->handle_toggle(*window_, *r_) && fe_) {
            // Alt+Enter merkt sich den Modus wie die Optionen (sacred.ini), damit der nächste Start so beginnt.
            UiSettings s = fe_->settings();
            s.mode = r_->display().mode;
            fe_->set_settings(s);
            if (!save_settings(ini_, s)) log_line("Sitzung: Anzeigemodus nicht gespeichert (%s)", ini_.c_str());
        }

        // Eingabe: Fenster, mit Testskript dessen Vorgaben.
        UiInput in;
        in.dt = dt;
        const State st = flow_.state();
        const bool film = st == State::Logos || st == State::Movie;
        if (auto_.showcase) {  // + und - sind die einzigen echten Eingaben, die etwas tun (außer Esc)
            const int before = tempo_.speed();
            tempo_.press(window_->take_plus_minus());
            if (tempo_.speed() != before)
                log_line("Schaufenster: Tempo %s", flow::showcase_speed_caption(tempo_.speed()).c_str());
        }
        sf_ = flow::ScriptFrame();
        if (pilot_) {
            flow::Autopilot& ap = pilot_->pilot();
            sf_ = ap.frame(*pilot_);
            for (const std::string& p : sf_.shots) shots_.push_back(p);
            if (ap.result() != flow::AutopilotResult::Running) {
                // Kopflos endet der Lauf nach dem letzten Bild; das Schaufenster zeigt das Ergebnis 10 s.
                if (done_at_ < 0) done_at_ = now;
                if (!auto_.showcase) quit_ = sf_.quit;
                if (auto_.showcase && !auto_.hold && now - done_at_ > 10.0) quit_ = true;
            }
            // Im Schaufenster beenden Esc und das Schließen den Lauf; sonst ändert keine echte Eingabe etwas.
            if (auto_.showcase && window_->key_down(VK_ESCAPE)) quit_ = true;
        } else if (script_) {
            sf_ = script_->frame(int32_t(flow_ms), flow::state_name(st),
                                 [this](const flow::ScriptStep& s, float& x, float& y) { return locate(s, x, y); });
            for (const std::string& m : sf_.messages) log_line("%s", m.c_str());
            for (const std::string& p : sf_.shots) shots_.push_back(p);
            if (sf_.quit) quit_ = true;
        }
        const bool manual = this->manual();
        if (manual) performance_key();
        shift_ = sf_.shift || (manual && window_->key_down(VK_SHIFT));
        ctrl_ = manual && window_->key_down(VK_CONTROL);
        trace_ms_ = int64_t(flow_ms);
        bool mouse = false;
        if (sf_.pointer) {
            in.mouse_x = sf_.mouse_x;
            in.mouse_y = sf_.mouse_y;
            mouse = sf_.left;
        }
        if (manual && window_->mouse_seen() && !sf_.pointer) {
            in.mouse_x = pointer_in_picture(window_->mouse_x(), window_->width(), r_->width());
            in.mouse_y = pointer_in_picture(window_->mouse_y(), window_->height(), r_->height());
        }
        if (manual) mouse = mouse || window_->mouse_left();
        in.mouse_down = mouse;
        in.mouse_pressed = mouse && !prev_mouse_;
        in.mouse_released = !mouse && prev_mouse_;
        prev_mouse_ = mouse;
        const bool k_up = keys_.edge(*window_, VK_UP), k_down = keys_.edge(*window_, VK_DOWN);
        const bool k_left = keys_.edge(*window_, VK_LEFT), k_right = keys_.edge(*window_, VK_RIGHT);
        const bool k_enter = keys_.edge(*window_, VK_RETURN), k_esc = keys_.edge(*window_, VK_ESCAPE);
        in.key_up = sf_.up || (manual && k_up);
        in.key_down = sf_.down || (manual && k_down);
        in.key_left = sf_.left_key || (manual && k_left);
        in.key_right = sf_.right_key || (manual && k_right);
        in.key_enter = sf_.enter || (manual && k_enter);
        in.key_escape = sf_.esc || (manual && k_esc);
        // Eingabefelder (Heldenname, Chat, Spielsuche): getippte Zeichen, Rücktaste und Entf mit Tastenwiederholung.
        const std::string typed = window_->take_typed();
        in.key_backspace = sf_.backspace || (manual && keys_.repeat(*window_, VK_BACK));
        in.key_delete = sf_.del || (manual && keys_.repeat(*window_, VK_DELETE));
        in.typed = (manual ? typed : std::string()) + sf_.typed;
        if (!opt_.shot_path.empty() && !shot_done && (fixed ? flow_ms / 1000.0 : now) >= opt_.shot_at) {
            shots_.push_back(opt_.shot_path);
            shot_done = true;
        }

        // Zeitraffer: Bilder mit Eingaben zeichnen immer, Dialogfenster werten Klicks beim Zeichnen aus.
        const bool input =
            in.mouse_down || in.mouse_released || in.key_enter || in.key_escape || !in.typed.empty() || menu_.is_open();
        // A recording leaves out the films and 9 of 10 steps of a rest: the hero only stands there.
        const bool cut = film || (pilot_ && pilot_->pilot().idle_frame());
        if (auto_.on && !cut) ++video_steps_;
        rec_due_ = rec_ && !cut && rec_->step();
        if (auto_.showcase) {
            // Menüs und Ladebilder werten Klicks beim Zeichnen aus und bleiben ganz; ausgelassen wird nur in Spiel
            // und Filmen.
            const bool forced = input || sf_.look || !shots_.empty() || !(st == State::Playing || film);
            draw_ = tempo_.draws(clock.seconds(), film, done_at_ >= 0, forced);
        } else {
            draw_ = rec_due_ || turbo_ <= 1 || st != State::Playing || input || sf_.look || !shots_.empty() ||
                    turbo_frame_++ % uint32_t(turbo_) == 0;
        }
        // Headless nobody looks at the frames: only saved pictures get pixels. Direct3D 9 also draws every 100th drawn
        // frame, so the run still goes through the renderer and the taskbar preview moves. A recording gives its video
        // frames pixels too.
        if (auto_.on && !auto_.showcase) {
            const bool sample = !rec_ && draw_ && std::string(r_->name()) == "Direct3D 9" && drawn_frames_++ % 100 == 0;
            r_->set_raster(sample || rec_due_ || !shots_.empty());
        }
        if (st != State::Playing) total_frames_ = 0;                    // Messfenster nur über Spielbilder
        window_->set_mouse_capture(st == State::Playing && !auto_.on);  // nur im laufenden Spiel, nicht in Menüs
        switch (st) {
            case State::Logos:
            case State::Movie:
                frame_movie();
                break;
            case State::Menu:
                frame_menu(in);
                break;
            case State::Loading:
                frame_loading();
                break;
            case State::Startup:
                frame_startup();
                break;
            case State::Playing:
            case State::GameMenu:
                frame_game(in, dt);
                if (st == State::Playing && session_) log_fps(now, frame_ms);
                break;
            case State::Quit:
                quit_ = true;
                break;
        }
        handle_requests();
        if (auto_.showcase) {
            const double due = tempo_.wait_until(clock.seconds(), film, done_at_ >= 0);
            while (clock.seconds() < due) sleep_ms(1);
        }
        if (!opt_.shot_path.empty() && shot_done && shots_.empty() && opt_.quit_after <= 0 && !script_ && !pilot_)
            break;
    }
    movie_.reset();
    if (auto_.on)
        log_line("Autopilot: %.0f s Video in 1x (ohne Filme, Rast gekürzt)", double(video_steps_) / Recorder::kFps);
    if (rec_ && !rec_->finish()) log_line("Aufnahme: ffmpeg ohne Ergebnis, siehe %s", auto_.record.c_str());
    leave_game();
    net_->leave(now_);
    if (!pilot_) return 0;
    // Vorzeitig beendet (Fenster geschlossen, Zeitgrenze von außen): wie ein Hänger.
    const flow::AutopilotResult result = pilot_->pilot().result();
    return int(result == flow::AutopilotResult::Running ? flow::AutopilotResult::Stuck : result);
}

void GameShell::start_multiplayer(const game::HeroChoice& h, const MultiplayerChoice& c) {
    std::string msg;
    if (c.mode == MultiplayerChoice::Mode::Host) {
        // Kann der Port nicht geöffnet werden, läuft das Spiel allein weiter (Meldung im Chat und im Log).
        net_->start_host(h, c, now_, &msg);
        flow_.start_game(h);
        return;
    }
    if (!net_->start_join(h, c, now_, &msg)) {
        log_line("Sitzung: Beitritt nicht möglich: %s", msg.c_str());
        fe_->open(Screen::Multiplayer);
        fe_->set_net_status("Beitritt nicht möglich: " + msg);
        return;
    }
    // Bis das Welcome kommt, zeigt das Frontend den Ladebildschirm (Fortschritt 0); Esc bricht ab.
    if (fe_->screen() != Screen::Loading) fe_->open(Screen::Loading);
    fe_->set_loading_progress(0);
}

}  // namespace

int run_game_shell(const Options& opt, const Vfs& vfs) {
    GameShell shell(opt, vfs);
    return shell.run();
}

}  // namespace sacred
