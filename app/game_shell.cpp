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
#include <string>
#include <vector>

#include "achievement_play.h"
#include "app.h"
#include "assets/texture.h"
#include "assets/vfs.h"
#include "audio/audio_device.h"
#include "autopilot_host.h"
#include "autosave_play.h"
#include "combat_view.h"
#include "core/background.h"
#include "core/file.h"
#include "core/image.h"
#include "core/log.h"
#include "display.h"
#include "flow/cheat_actions.h"
#include "flow/cheats.h"
#include "flow/flow.h"
#include "flow/loading_steps.h"
#include "flow/script.h"
#include "flow/showcase.h"
#include "flow/soundtrack.h"
#include "game/arts.h"
#include "game/camera.h"
#include "game/follower_potion.h"
#include "game/hero_character.h"
#include "game/horses.h"
#include "game/mod_scripts.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "gamedata/hero_save.h"
#include "gamedata/sound_bank.h"
#include "gamedata/sound_names.h"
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
#include "input_frame.h"
#include "interact/interaction.h"
#include "interact_view.h"
#include "key_play.h"
#include "menu_play.h"
#include "model/mdl.h"
#include "model/render.h"
#include "net_play.h"
#include "performance_play.h"
#include "platform/window.h"
#include "portal_view.h"
#include "record_play.h"
#include "rules/item_compare.h"
#include "rules/item_rules.h"
#include "save_play.h"
#include "scene/actor_models.h"
#include "scene/actor_scene.h"
#include "scene/lighting.h"
#include "scene/streamer.h"
#include "scene/texture_pages.h"
#include "scene/world_scene.h"
#include "script_driver.h"
#include "shared_chest_play.h"
#include "sound_settings.h"
#include "ui/font.h"
#include "ui/frontend.h"
#include "ui/frontend_assets.h"
#include "ui/settings.h"
#include "ui/widgets.h"
#include "video/movie_player.h"
#include "video/movie_screen.h"
#include "video/movie_table.h"
#include "world/world.h"
#include "world_control.h"
#include "world_effects.h"

namespace sacred {
namespace {

using flow::FlowRequest;
using flow::State;

// What the caches of a session may take: a 32 bit process has 2 GB for everything.
constexpr size_t kTextureCacheBytes = 32u << 20;
constexpr size_t kItemPictureBytes = 24u << 20;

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
    MenuParts menu_parts();
    ScriptParts script_parts();
    void refresh_saves();
    void handle_save_event(const FrontendEvent& e);
    // Menü im Spiel: 0 das Menü, 1 Optionen, 2 Fenster der Spielstände, 3 options opened by their key
    int esc_sub_ = 0;
    SavePlay saves_;         // Spielstände (save_play.h)
    AutosavePlay autosave_;  // Auto-Save der Engine (autosave_play.h), nie im Original-Modus
    void autosave_frame(double dt, const flow::FoeSurvey& foes);
    AchievementPlay achievements_;  // Erfolge (achievement_play.h), nie im Original-Modus
    void achievements_frame(double dt);
    KeyPlay key_play_{KeyParts{window_, keys_, settings_, original_, sf_.press}};
    void handle_keys(const KeyRequests& keys);
    void open_game_screen(Screen screen);
    void store_performance_level();
    hud::HelpScreen help_screen() const;
    void start_events();
    void begin_load(int slot);
    bool load_from_game_ = false;  // der laufende Ladevorgang eines Spielstands kam aus dem Spiel, nicht aus dem Menü
    void frame_loading();
    void frame_startup();
    void frame_game(const UiInput& in, double dt);
    // What the parts of one game frame share.
    struct GameFrame {
        double dt = 0;
        double day_minutes = 0;    // the time of day the frame began with
        bool chat_used = false;    // the chat input took the keys
        bool chat_open = false;    // chat or internal menu take the keys
        bool menu_typing = false;  // the internal menu is open
        bool art_click = false;    // right button into the world: a combat art
        bool esc_used = false;     // Esc went to the game: the Esc menu does not see it
        MenuKeys menu_keys;
        hud::HudFrame hud;
    };
    struct InterfaceInput {
        bool map_key = false;
        hud::HudInput hud;
        bool manual = false;  // the keys of the window count
        bool right = false;   // right button held
    };
    // The windows that take the input before the bar and the backpack.
    struct WindowFrames {
        hud::SmithFrame smith;
        hud::MasterFrame master;
        hud::HorseFrame horse;
        hud::ChestFrame chest;
        hud::MerchantFrame trade;
        hud::QuestBookFrame book;
    };
    InterfaceInput read_interface_input(const UiInput& in, const GameFrame& gf);
    hud::HudFrame frame_interface(const UiInput& in, InterfaceInput& ii, double day_minutes);
    hud::MapFrame frame_maps(const UiInput& in, InterfaceInput& ii);
    WindowFrames frame_windows(hud::HudInput& hi);
    void play_ui_sounds(const std::vector<uint32_t>& sounds);
    bool world_input(const UiInput& in, const GameFrame& gf);
    void world_keys(double dt);
    void update_world(double dt, double day_minutes);
    void play_script_voice();
    void follow_camera(double dt);
    void draw_game(const UiInput& in, const GameFrame& gf);
    void draw_world(const scene::GunFx::Art& gun_art, std::vector<scene::SceneObject>& objects, double day_minutes);
    void draw_world_signs(const UiInput& in, bool over_ui);
    void draw_interface(const UiInput& in, double day_minutes);
    void draw_dialogs(const UiInput& in, const GameFrame& gf);
    void draw_game_menu(const UiInput& in, bool esc_used);
    void draw_game_cursor(const UiInput& in);
    void present_game(bool want_picture);
    // The parts of run().
    bool start_run();
    int finish_run();
    void frame_state(State st, const UiInput& in, double dt);
    void read_start_args();
    void start_from_args();
    void handle_display_toggle();
    void take_script_frame(double now, double flow_ms, State st);
    void choose_drawing(const UiInput& in, State st, const Clock& clock);
    void handle_requests();
    void start_movies(const std::vector<int>& cues);
    void leave_game();
    bool loading_step();
    void apply_start_teleport();
    void apply_start_wear();
    void save_shots(const Image& capture);
    void performance_key();  // Ctrl+F11

    const Options& opt_;
    const Vfs& vfs_;
    std::unique_ptr<Window> window_;
    DisplayControl* display_ = nullptr;
    std::unique_ptr<DisplayControl> display_owner_;
    PerformancePlay performance_;  // display and frame rate log (performance_play.h); r_ and net_ point into it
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
    bool prev_right_ = false, game_cursor_ = false;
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
    bool jumped_ = false;  // this session was reached by a jump: no saves of its own
    int turbo_ = 1;        // -turbo N: gezeichnet wird jedes N-te Spielbild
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
    WorldEffects effects_;               // weather, script particles and art effects (world_effects.h)
    const char* weather_arg_ = nullptr;  // -weather rain|fog|snow|none[:Stärke]
    // Paket interact: Klicks auf Kreaturen und Objekte, Dialoge, Auslöser, Behälter (docs/module-interact.md).
    std::unique_ptr<interact::Interaction> interact_;
    std::unique_ptr<hud::HeroItemSink> item_sink_;  // Ablage der Interaktion im Inventar des Helden
    InteractView interact_view_;
    // Gegenstandsvergleich im Tooltip (Karte 3346): Einstellung compare_tooltip, nie im Original-Modus; Sprache der
    // Überschrift wie die des internen Menüs. apply_tip_compare gibt es in jedem Bild an die Fenster weiter.
    hud::TipCompare tip_compare_;
    hud::TipLanguage tip_language_ = hud::TipLanguage::English;
    void apply_tip_compare();
    PortalView portal_view_;  // Wegpunkte: Tore und Auswahlliste
    game::OriginalCamera original_camera_;
    game::WindowViewOffset window_offset_;  // the view beside the open equipment window
    game::ViewGlide view_glide_;            // the same for our own camera
    CombatView combat_view_;                // Kampf: Klick auf Gegner, Töne, Schadenszahlen (docs/module-combat.md)
    WorldControl world_control_;            // clicks into the world and the held button (world_control.h)
    WorldTargets world_targets() const;
    InteractHover hover_;
    int load_phase_ = 0;
    game::View view_;
    double zoom_base_ = 1;
    bool follow_ = true;
    // Zeit des Bildes seit dem Laden (Wasser, Haltedauer) und Alter für den Modell-Cache: beide wachsen mit demselben
    // dt wie die Logik; cache_time_ läuft über Sitzungen weiter, weil die Modelle (actor_models_) sie überleben.
    double game_time_ = 0, cache_time_ = 0;
    bool shift_ = false;  // Umschalt in diesem Bild: der Held geht
    bool ctrl_ = false;   // Strg in diesem Bild: Klick schlägt von der Stelle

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
    // Maus und Tasten des Fensters gelten
    bool manual() const { return !pilot_ && (!script_driver_.on() || script_driver_.takes_input()); }
    // Teleportersteine (#3748): die Liste der Hauptwelt ist offen und die Einstellung waypoint_map wählt die Karte.
    bool stone_map_wanted() const {
        return !original_ && settings_.waypoint_map && interact_ && interact_->portal_menu().open &&
               !interact_->portal_menu().underworld;
    }
    void draw_overlay(const UiInput& in);
    std::vector<std::string> shots_;
    bool quit_ = false;
    KeyEdges keys_;
    InputReader input_;
    flow::ScriptFrame sf_;
    const char* start_tp_ = nullptr;    // -tp CX,CY[,E]: einmal nach dem ersten Laden
    const char* start_wear_ = nullptr;  // -wear TYP,TYP,...: einmal nach dem ersten Laden anlegen
    bool gold_given_ = false;           // -gold N: einmal
    // Uhrzeit der neuen Uhr in Minuten. -daytime HH:MM verstellt nur, was zu sehen und zu hören ist (Leiste, Weltfarbe,
    // Musik), nicht die Spielzeit; für Bilder und zum Ausprobieren.
    int day_start_ = game::kNewClockMinutes;
    // Last, they refer to the members above.
    ScriptDriver script_driver_{script_parts()};  // the test script (-script)
    MenuPlay menu_play_{menu_parts()};            // the internal menu (F10)
};

MenuParts GameShell::menu_parts() {
    return {vfs_,
            ini_,
            original_,
            auto_,
            sf_,
            achievements_,
            window_,
            r_,
            net_,
            session_,
            fe_,
            game_ui_,
            flow_,
            keys_,
            settings_,
            cheats_,
            soundtrack_,
            performance_,
            autosave_,
            chest_play_,
            interact_view_,
            effects_,
            tip_language_,
            jumped_,
            follow_,
            turbo_,
            day_start_,
            [this] { return manual(); },
            [this] { return script_driver_.on() && !pilot_; },
            [this] { return other_window_open(); }};
}

ScriptParts GameShell::script_parts() {
    return {r_,
            fe_,
            bank_,
            book_,
            session_,
            interact_,
            net_,
            saves_,
            effects_,
            soundtrack_,
            view_,
            follow_,
            [this](int slot) { begin_load(slot); },
            [this](const game::CellPos& c) { teleport(c); }};
}

void GameShell::open_window() {
    ini_ = arg_value("-ini") ? arg_value("-ini") : default_settings_path();
    const bool have_ini = settings_file_allowed() && load_settings(ini_, &settings_);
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
    menu_play_.read_menu_key_arg();
    menu_play_.read_loot_arg();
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
    soundtrack_.set_levels(sound_levels(settings_));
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
        // Silent too while recording (DirectShow would play past the recording to the sound card) and without music
        // (the films carry it in their sound).
        const bool silent = !settings_.opt.sound || rec_ || arg_flag("-mute") || arg_flag("-showcase-nomusic") ||
                            (auto_.on && !auto_.sound);
        if (movie_->start(p, nullptr, silent ? MovieAudio::Off : MovieAudio::Device))  // logs why not
            log_line("Film: %s", p.c_str());
        else
            movie_.reset();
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
    const MenuKeys menu_keys = menu_play_.main_menu_keys(in, to_menu);
    Image capture;
    if (begin_ui_frame()) {
        fe_->frame(r_.get(), r_->width(), r_->height(), to_menu);
        // Mauszeiger des Originals auch in den Menüs (MOUSE_MAIN, Spitze am Punkt; initApp legt ihn bei 0x8173FE als
        // Zeiger der Menüs an, OpenSacred docs/re/cursor.md; im Orakel slice1a/p02-menu bei (1000, 600) zu sehen).
        game_ui_->begin(r_.get(), fe_->ui_scale(r_->width(), r_->height()), in);
        if (menu_play_.is_open()) menu_play_.draw_menu(*game_ui_, in, menu_keys);
        hud_.draw_cursor(*game_ui_, nullptr, in.mouse_x, in.mouse_y);
        draw_overlay(in);
        r_->end_frame(shots_.empty() && !rec_due_ ? nullptr : &capture);
        save_shots(capture);
    } else {
        fe_->frame(nullptr, r_->width(), r_->height(), to_menu);
        menu_play_.menu_without_frame(in, menu_keys);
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
            case FrontendEvent::Kind::PreviewSound:
                soundtrack_.set_levels(sound_levels(e.settings));
                break;
            case FrontendEvent::Kind::PlaySound:
                if (e.name == "voice")
                    voice_ = soundtrack_.voice(e.id, 0.8f);
                else
                    soundtrack_.sound(e.id, 0.8f, e.pan);
                break;
            case FrontendEvent::Kind::StopVoice:
                soundtrack_.stop(voice_);
                voice_ = 0;
                break;
            case FrontendEvent::Kind::ApplySettings: {
                settings_ = e.settings;  // z. B. "Intro-Filme überspringen" gilt ab sofort
                soundtrack_.set_levels(sound_levels(settings_));
                DisplaySettings d = e.settings.display();
                if (original_) d.width = 1024, d.height = 768;  // die gewählte Auflösung wird nur gespeichert
                // Die Aufnahme bleibt in 1920x1080, auch wenn der Lauf die Optionen bestätigt.
                const bool ok = rec_ || display_->apply(*r_, d);
                const bool saved = settings_file_allowed() && save_settings(ini_, e.settings);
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
                window_offset_.reset();
                view_glide_.reset();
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
                effects_.reset(*pages_, *lookup_);
                if (weather_arg_) {  // -weather rain|fog|snow|none, mit :Stärke (Vorgabe 60)
                    const std::string w = weather_arg_;
                    const size_t colon = w.find(':');
                    effects_.set_weather(w.substr(0, colon),
                                         colon == std::string::npos ? 60 : std::atoi(w.c_str() + colon + 1));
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
    // The engine has loaded its data before the logos (open_frontend): it shows each step of the original
    // (flow::kStartupSteps) for one frame and does not copy the original's loading time.
    const int n = int(flow::kStartupSteps.size());
    if (startup_step_ == 0 && fe_->screen() != Screen::Loading) fe_->open(Screen::Loading);
    fe_->set_loading_progress(flow::kStartupSteps[startup_step_].percent / 100.0f);
    fe_->set_loading_step(flow::kStartupSteps[startup_step_].name);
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
        menu_play_.cancel_jump();
        leave_game();
        net_->leave(now_);
        flow_.loading_failed();
        fe_->open(Screen::Main);
        return;
    }
    flow::LoadKind kind = flow::LoadKind::NewGame;
    if (saves_.pending()) kind = load_from_game_ ? flow::LoadKind::SaveFromGame : flow::LoadKind::SaveFromMenu;
    const flow::LoadingBar bar = flow::loading_bar(kind, load_phase_, session_ ? session_->progress() : 0.0f);
    fe_->set_loading_step(bar.step);
    fe_->set_loading_progress(bar.fill);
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
    const bool jumping = menu_play_.finish_jump();
    if (jumping) cues.clear();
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
    scene.menu_open = menu_play_.is_open();
    scene.loading = saves_.pending();
    scene.foes = foes;
    if (autosave_.frame(scene, saves_, *session_, *interact_) && menu_play_.is_open())
        menu_play_.show_autosave_status();
}

// Erfolge (achievement_play.h): die Einstellung gilt nie im Original-Modus (der Autopilot erzwingt ihn) und nicht in
// einer Mehrspielersitzung; das Konto schreibt es nicht im Hintergrund und nicht unter einem Testskript.
void GameShell::achievements_frame(double dt) {
    AchievementContext where;
    where.original_mode = original_;
    where.multiplayer = net_->in_session();
    static const bool background = background_mode();  // every frame, the variable is set before the loop
    where.persist = !background && !script_driver_.on() && !pilot_;
    where.german = menu_play_.german();
    where.dt = dt;
    achievements_.update(*session_, settings_, where);
}

// Ab dem Zustand "Spiel läuft" melden Kampf, Quests, Gold und Beute dem Ereignisbus (GameSession::start_events).
void GameShell::start_events() {
    if (session_) session_->start_events();
}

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

void GameShell::leave_game() {
    set_game_cursor(false);
    autosave_.reset();
    achievements_.reset();
    jumped_ = false;
    key_play_.resume();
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

WorldTargets GameShell::world_targets() const {
    return {*session_, interact_.get(), actors_->hits(), view_, interact_view_, combat_view_, portal_view_};
}

void GameShell::frame_game(const UiInput& in, double dt) {
    game::GameSession& s = *session_;
    view_.width = r_->width();
    view_.height = r_->height();
    const bool running = flow_.game_running();
    if (mod_scripts_ && running) mod_scripts_->frame(dt);

    script_driver_.run_commands(sf_.game);

    GameFrame gf;
    gf.dt = dt;
    gf.day_minutes = day_start_ + s.time() * game::kGameSecondsPerSecond / 60.0;
    set_game_cursor(true);
    // Chat im Mehrspieler: Enter öffnet die Eingabe; solange sie offen ist, gehören Tasten ihr.
    gf.chat_used = running && net_->chat_input(in);
    // Internes Menü (#3795, HANDBUCH 37): die Taste menu_key (Vorgabe F10) öffnet und schließt es, solange es offen
    // ist, gehören ihm die Tasten wie dem Chat. Jede Taste wird hier genau einmal je Bild abgefragt (KeyEdges).
    const bool manual_keys = this->manual() && !gf.chat_used;
    const int wheel = this->manual() ? window_->take_wheel() / 120 : 0;  // Rasten; ein Rad außerhalb des Menüs verfällt
    // Weltkarte und Questbuch zeichnen über dem Menü: bei ihnen gibt es keines.
    const bool covered = maps_.world_open() || book_.is_open();
    gf.menu_keys = menu_play_.menu_input(running && !covered, manual_keys, wheel);
    if (!running || covered) menu_play_.close();
    gf.menu_typing = menu_play_.is_open();
    portal_view_.set_map_mode(stone_map_wanted());
    gf.chat_open = gf.chat_used || net_->chat_open() || gf.menu_typing;
    // Spieloberfläche (engine/hud): erst die Logik, gezeichnet wird nach der Welt. Sie nimmt Klicks über Leiste
    // und Fenstern, die Tasten I, C, Leertaste und Esc, solange ein Fenster offen ist.
    if (running && s.has_character() && !(interact_ && interact_->window_open())) {
        InterfaceInput ii = read_interface_input(in, gf);
        gf.hud = frame_interface(in, ii, gf.day_minutes);
        gf.art_click = ii.hud.right_pressed && !gf.menu_typing;
    }
    if (running) {
        gf.esc_used = world_input(in, gf);
        update_world(dt, gf.day_minutes);
    }
    if (follow_) follow_camera(dt);
    script_driver_.trace_frame();
    net_->world_frame(s, interact_.get(), now_, dt);
    if (!draw_) return;  // Zeitraffer
    draw_game(in, gf);
}

GameShell::InterfaceInput GameShell::read_interface_input(const UiInput& in, const GameFrame& gf) {
    InterfaceInput ii;
    const bool manual = this->manual() && !gf.chat_open;
    ii.manual = manual;
    hud::HudInput& hi = ii.hud;
    hi.mouse_x = in.mouse_x;
    hi.mouse_y = in.mouse_y;
    // Ein Klick auf das Menü gehört nicht der Oberfläche darunter.
    hi.left_pressed = in.mouse_pressed && !menu_play_.over(in.mouse_x, in.mouse_y);
    ii.right = sf_.right || (manual && window_->mouse_right());
    hi.right_pressed = ii.right && !prev_right_;
    prev_right_ = ii.right;
    const KeyRequests keys = key_play_.read(hi, manual, !net_->in_session());
    ii.map_key = keys.map;
    handle_keys(keys);
    hi.key_inventory = hi.key_inventory || sf_.key_i;
    hi.key_character = hi.key_character || sf_.key_c;
    hi.key_potion = hi.key_potion || sf_.space;
    hi.key_book = hi.key_book || sf_.key_l;
    hi.key_escape = in.key_escape && !gf.chat_open;
    hi.dt = gf.dt;
    if (key_play_.paused()) {  // own choice: the game at rest takes no orders and no potions
        hud::HudInput still;
        still.mouse_x = hi.mouse_x, still.mouse_y = hi.mouse_y;
        hi = still;
    }
    return ii;
}

void GameShell::handle_keys(const KeyRequests& keys) {
    // Schnellspeichern F9 (Platz 0, QUICKSAVE) und Schnellladen F8, wie im Original (saves.md "Seen").
    if (keys.quick_save && !interact_->window_open()) saves_.save(0, "QUICKSAVE", session_.get(), interact_.get());
    if (keys.quick_load) begin_load(0);
    // Jetzt speichern (Auto-Save, Vorgabe F6).
    if (keys.save_now) autosave_.request_now();
    if (keys.options) open_game_screen(Screen::Options);
    if (keys.save_window) open_game_screen(Screen::Saves);
    if (keys.heal_follower && game::heal_follower(*session_)) play_ui_sounds({hud::kSoundDrink[0], hud::kSoundUseItem});
    if (keys.next_performance_level && performance_.next_level()) store_performance_level();
    if (!keys.screenshot) return;
    const std::string path = next_screenshot_path();
    if (!path.empty()) shots_.push_back(path);
}

// The menu over the game, at once on the options or the save window; both return to the game.
void GameShell::open_game_screen(Screen screen) {
    if (flow_.state() != State::Playing) return;
    flow_.escape();
    if (flow_.state() != State::GameMenu) return;
    sf_.press = flow::KeyPress();  // used up: the same key closes the options
    if (screen == Screen::Options) {
        esc_sub_ = 3;
        fe_->open(screen);
    } else {
        esc_sub_ = 2;
        fe_->open_saves(true);
    }
}

hud::HudFrame GameShell::frame_interface(const UiInput& in, InterfaceInput& ii, double day_minutes) {
    game::GameSession& s = *session_;
    game_ui_->begin(nullptr, fe_->ui_scale(r_->width(), r_->height()), in);
    const hud::MapFrame wf = frame_maps(in, ii);
    chest_play_.configure(settings_.shared_chest, game::ChestGate{original_, auto_.on, net_->is_guest()}, ini_);
    const WindowFrames w = frame_windows(ii.hud);
    apply_tip_compare();
    hud_.set_night_form(s.has_combat() && s.combat().arts().night_form());
    hud::HudFrame hf = hud_.frame(*game_ui_, ii.hud, s.character(), day_minutes);
    play_ui_sounds(hf.sounds);
    hf.over_ui = hf.over_ui || w.trade.over_ui || w.book.over_ui || wf.over_ui || w.smith.over_ui || w.master.over_ui ||
                 w.horse.over_ui || w.chest.over_ui;
    hf.click_used = hf.click_used || w.trade.click_used || w.book.click_used || wf.click_used || w.smith.click_used ||
                    w.horse.click_used || w.chest.click_used || w.master.click_used;
    hf.escape_used =
        hf.escape_used || w.trade.escape_used || w.book.escape_used || wf.escape_used || w.horse.escape_used;
    if (!hf.message.empty()) log_line("Oberfläche: %s", hf.message.c_str());
    if (hf.open_options) flow_.escape();
    if (!interact_->blocks_world() && !s.host().cinema() && !(s.has_combat() && s.combat().hero_dead())) {
        if (hf.collect) interact_->collect(settings_.opt.pickup_auto);
        if (hf.drop_held && !hf.over_ui) WorldControl::throw_item(world_targets(), in.mouse_x, in.mouse_y);
    }
    return hf;
}

// Karten zuerst: M, Knopf Karte, Esc; die offene Weltkarte nimmt die Eingabe (map_screens.h).
hud::MapFrame GameShell::frame_maps(const UiInput& in, InterfaceInput& ii) {
    game::GameSession& s = *session_;
    hud::MapInput mi;
    mi.left_down = in.mouse_down;
    mi.right_down = ii.right;
    mi.key_m = sf_.key_m || ii.map_key;
    mi.overview_held = sf_.tab || (ii.manual && (window_->key_down(VK_TAB) || window_->mouse_middle()));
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
    const hud::MapFrame wf = maps_.before_hud(*game_ui_, ii.hud, mi, hud_, s, map_blocked);
    if (wf.opened) book_.hide();
    if (wf.stone >= 0) {
        log_line("Teleporterstein %d auf der Weltkarte gewählt: %s", wf.stone,
                 interact_->use_portal(wf.stone) ? "Reise" : "nicht möglich");
        maps_.world().close();
    } else if (was_travel && !maps_.world_open()) {
        interact_->close_portals();  // Esc, Kreuz oder M auf der Reise-Karte: keine Reise
    }
    return wf;
}

GameShell::WindowFrames GameShell::frame_windows(hud::HudInput& hi) {
    WindowFrames w;
    if (!interact_) return w;
    game::GameSession& s = *session_;
    w.smith = smith_.before_hud(*game_ui_, hi, hud_, *interact_, s.character());
    w.horse = horse_.before_hud(*game_ui_, hi, *interact_, s);
    play_ui_sounds(w.horse.sounds);
    if (!w.horse.message.empty()) log_line("Pferd: %s", w.horse.message.c_str());
    play_ui_sounds(w.smith.sounds);
    if (!w.smith.message.empty()) log_line("Schmied: %s", w.smith.message.c_str());
    w.master = master_.before_hud(*game_ui_, hi, {hud_, *interact_, s.character()});
    play_ui_sounds(w.master.sounds);
    if (!w.master.message.empty()) log_line("Kampfmeister: %s", w.master.message.c_str());
    w.trade = trade_.before_hud(*game_ui_, hi, hud_, *interact_, s.character());
    play_ui_sounds(w.trade.sounds);
    if (!w.trade.message.empty()) log_line("Handel: %s", w.trade.message.c_str());
    w.chest = chest_play_.before_hud(*game_ui_, hi, hud_, ChestWorld{saves_, s, *interact_, settings_.autosave_slots});
    w.book = book_.before_hud(*game_ui_, hi, hud_, *interact_, s.character());
    play_ui_sounds(w.book.sounds);
    return w;
}

void GameShell::play_ui_sounds(const std::vector<uint32_t>& sounds) {
    for (const uint32_t id : sounds)
        if (bank_) soundtrack_.sound(uint16_t(id), 1.0f, 0.0f);
}

// Zeiger und Tasten in der Welt. true: Esc ging an das Spiel.
bool GameShell::world_input(const UiInput& in, const GameFrame& gf) {
    const bool own_keys = this->manual() && !gf.chat_used && !net_->chat_open() && !gf.menu_typing;
    if (key_play_.paused() && !gf.menu_typing) {
        if (in.key_escape) key_play_.resume();
        return in.key_escape;
    }
    WorldPointer pointer;
    pointer.x = in.mouse_x;
    pointer.y = in.mouse_y;
    pointer.left = in.mouse_down;
    pointer.walk = shift_;
    pointer.on_the_spot = ctrl_;
    pointer.items_first = this->manual() && window_->key_down(VK_MENU);
    pointer.manual = this->manual();
    pointer.over_ui = gf.hud.over_ui;
    pointer.click_used = gf.hud.click_used;
    pointer.over_menu = menu_play_.over(in.mouse_x, in.mouse_y);
    world_control_.mouse(world_targets(), pointer, game_time_, gf.dt);
    WorldControl::cast_art(
        world_targets(), pointer, gf.art_click,
        {own_keys, settings_.quick_cast && !original_, [this](KeyAction a) { return key_play_.pressed(a); }});
    if (own_keys) world_keys(gf.dt);
    if (sf_.key_h && interact_ && interact_->horse_key()) log_line("Pferdetaste");
    bool esc_used = false;
    if (in.key_escape && !gf.chat_used) {
        if (gf.menu_typing)
            menu_play_.back();  // bricht eine Eingabe oder den Tastenfang ab, sonst schließt es
        else if (interact_ && interact_->portal_menu().open)
            interact_->close_portals();
        else if (!gf.hud.escape_used)
            flow_.escape();  // Esc schließt erst die Fenster der Oberfläche, dann das Esc-Menü
        esc_used = true;
    }
    // Enter: erster Knopf des Dialogfensters bzw. Fenster ohne Knöpfe schließen (vermutet, OpenSacred: zwei
    // Methoden des Fensters führen den ersten oder zweiten Knopf aus).
    if (interact_ && interact_->window_open() && in.key_enter && !gf.chat_used && !net_->chat_open() && !gf.menu_typing)
        interact_->choose(0);
    return esc_used;
}

void GameShell::world_keys(double dt) {
    view_.zoom = key_play_.zoom(view_.zoom, zoom_base_, dt);
    if (keys_.edge(*window_, VK_PRIOR)) view_.zoom = (std::min)(4.0, view_.zoom * 1.25);
    if (keys_.edge(*window_, VK_NEXT)) view_.zoom = (std::max)(0.25, view_.zoom / 1.25);
    if (window_->key_down(VK_HOME)) view_.zoom = zoom_base_;
    if (key_play_.pressed(KeyAction::Follow)) follow_ = true;
    // Das eigene Pferd rufen, besteigen oder absteigen (Knopf der Bildnisspalte im Original, Vorgabe H).
    if (key_play_.pressed(KeyAction::Horse) && interact_ && interact_->horse_key()) log_line("Pferdetaste");
}

void GameShell::update_world(double dt, double day_minutes) {
    game::GameSession& s = *session_;
    game_time_ += dt;
    cache_time_ += dt;
    const Clock tu;
    // Die Weltkarte hält ein Spiel allein an (0x6C7BB0).
    const bool map_pause = maps_.world_open() && !net_->in_session();
    const bool menu_pause = (menu_play_.is_open() || key_play_.paused()) && !net_->in_session();
    s.shake().set_enabled(settings_.opt.screen_quake != 0);
    s.shake().update(dt);  // before the session: what it sends now starts at its full height
    if (!map_pause && !menu_pause && (!interact_ || !interact_->paused())) s.update(dt);
    if (!map_pause && !menu_pause && interact_) interact_->update(dt);
    performance_.add_update(tu.seconds() * 1000.0);
    if (s.has_combat()) {
        const std::vector<game::CombatEvent> events = s.combat().take_events();
        soundtrack_.combat(events);
        combat_view_.play(s, events, view_, soundtrack_, bank_.get());
        combat_view_.play(s, net_->forms().take_sounds(), view_, soundtrack_, bank_.get());
        combat_view_.loops(s, soundtrack_, bank_.get());
    }
    for (const game::MusicRequest& m : s.host().take_music()) soundtrack_.request(m);
    const flow::FoeSurvey foes = flow::survey_foes(s);
    const game::Hero& hero = s.game().hero();
    soundtrack_.update(dt, s.store().archive().find(hero.cell_x() / kSectorCells, hero.cell_y() / kSectorCells),
                       {int(day_minutes) % game::kMinutesPerDay, foes});
    play_script_voice();
    // AutoSave (121): in den ersten freien Platz, benannt nach dem Text des Auftrags. Nicht unter dem Autopiloten,
    // dessen Route die Zeilen des Speicherfensters zählt.
    for (const game::AutoSaveRequest& a : s.host().take_autosaves())
        if (settings_.opt.autosave && !pilot_ && !jumped_ && !net_->in_session() && interact_)
            saves_.save(
                -1, a.key.empty() ? s.data().texts.text_by_number(uint32_t(a.number)) : interact_->display_text(a.key),
                &s, interact_.get());
    autosave_frame(dt, foes);
    achievements_frame(dt);
    effects_.update(dt, {s, view_, soundtrack_, net_->forms(), *actor_models_, bank_ != nullptr, follow_, map_pause});
    // Kinobalken: 30 Bildzeilen je Sekunde bis 64, danach ebenso zurück (0x758ED0).
    cinema_bars_ = std::clamp(cinema_bars_ + float(s.host().cinema() ? 30.0 : -30.0) * float(dt), 0.0f, 64.0f);
    const std::vector<int> films = s.host().take_movies();
    const bool skip = jumped_ && game_time_ < 5.0;  // the opening film of a new game a jump started
    if (!films.empty() && !skip)
        flow_.game_movies(films);
    else if (s.host().take_leave_game())
        flow_.main_menu();  // InfoPlayer 6 after the end film: the credits follow from the main menu (Extras)
}

// PlaySound: eine Zeile zur Zeit, die neue löst die alte ab, das Schließen des Fensters beendet sie (0x693FB0).
void GameShell::play_script_voice() {
    uint32_t line = interact_ ? interact_->take_collect_voice() : 0;
    for (const std::string& snd : session_->host().take_sounds())
        if (const uint32_t id = script_sound_id(snd)) line = id;
    const bool talking = interact_ && interact_->window_open();
    if (script_voice_ && (line || (script_talk_ && !talking))) {
        soundtrack_.stop(script_voice_);
        script_voice_ = 0;
    }
    script_talk_ = talking;
    if (line && bank_) script_voice_ = soundtrack_.voice(line, 1.0f);
}

void GameShell::follow_camera(double dt) {
    game::GameSession& s = *session_;
    const game::Hero& hero = s.game().hero();
    window_offset_.update(hud_.inventory_open());
    // The offset counts pixels of the picture, as the windows do; the camera counts pixels of the world.
    const double world_px = fe_->ui_scale(r_->width(), r_->height()).scale / view_.zoom;
    if (original_) {  // Kamera wie das Original (game/camera.h OriginalCamera)
        const game::ViewOffset o = window_offset_.offset();
        original_camera_.follow(hero.x, hero.y, s.game().hero_height(), {int(o.x * world_px), int(o.y * world_px)});
        view_.cam_x = original_camera_.x;
        view_.cam_y = original_camera_.y;
    } else {
        constexpr double kBodyHeight = 50.0;  // our camera looks at the hero's body, the original's at his feet
        const double body = kBodyHeight * game::kModelPixels * game::kViewCos;
        double goal_x = 0, goal_y = 0;
        if (window_offset_.open()) {
            const game::ViewOffset rest = game::resting_offset(window_offset_.offset());
            goal_x = rest.x * world_px;
            goal_y = rest.y * world_px + body;
        }
        view_glide_.update(dt, goal_x, goal_y);
        view_.cam_x = game::units_to_px_x(hero.x, hero.y) + view_glide_.x;
        view_.cam_y = game::units_to_px_y(hero.x, hero.y) -
                      s.game().hero_height() * game::kModelPixels * game::kViewCos - body + view_glide_.y;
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

void GameShell::draw_game(const UiInput& in, const GameFrame& gf) {
    game::GameSession& s = *session_;
    std::vector<scene::SceneObject> objects;
    const Clock tc;
    actor_models_->begin_frame(cache_time_);
    lookup_->trim(kTextureCacheBytes);
    item_pictures_->trim(*r_, kItemPictureBytes);
    const scene::GunFx::Art gun_art{*r_, view_, *pages_, *lookup_};
    effects_.add_craters(gun_art, objects);  // before the figures
    actors_->collect(view_, cache_time_, objects);
    net_->game_frame(s, now_, cache_time_, gf.dt, view_, objects);
    scene_->pump(view_);
    performance_.add_collect(tc.seconds() * 1000.0);
    const bool want_picture = saves_.picture().wants(now_);
    if (want_picture) r_->set_raster(true);
    if (!begin_ui_frame()) {
        menu_play_.menu_without_frame(in, gf.menu_keys);
        return;
    }
    draw_world(gun_art, objects, gf.day_minutes);
    r_->set_filter(TextureFilter::Linear);
    net_->draw_overlay(*r_, *game_ui_, fe_->ui_scale(r_->width(), r_->height()), s, view_, now_);
    if (s.has_combat()) {  // Schadenszahlen über den Köpfen, unter der Oberfläche
        game_ui_->begin(r_.get(), fe_->ui_scale(r_->width(), r_->height()), in);
        r_->set_filter(TextureFilter::Linear);
        combat_view_.draw(*game_ui_, s, view_);
    }
    // Schilder und Zeichen gehören zur Welt und liegen unter der Oberfläche.
    if (interact_ && flow_.state() == State::Playing) draw_world_signs(in, gf.hud.over_ui);
    if (s.has_character()) draw_interface(in, gf.day_minutes);
    if (cinema_bars_ > 0) {
        const float w = float(r_->width()), h = cinema_bars_ * float(r_->height()) / 768.0f;
        r_->fill_rect(RectF{0, 0, w, h}, 0xff000000u);
        r_->fill_rect(RectF{0, float(r_->height()) - h, w, h}, 0xff000000u);
    }
    if (interact_ && flow_.state() == State::Playing) draw_dialogs(in, gf);
    // Übersichtskarte über der Oberfläche, unter dem Questbuch.
    if (s.has_character() && flow_.state() == State::Playing && cinema_bars_ <= 0 &&
        !(interact_ && interact_->window_open())) {
        game_ui_->begin(r_.get(), fe_->ui_scale(r_->width(), r_->height()), in);
        maps_.draw_overview(*game_ui_, s, interact_.get(), gf.day_minutes, settings_.opt.map_alpha,
                            settings_.opt.explore_map != 0);
        if (settings_.minimap && !original_ && !hud_.any_window_open() && !book_.is_open())
            maps_.draw_minimap(*game_ui_, s, interact_.get(), {gf.day_minutes, settings_.opt.explore_map != 0});
    }
    // Questbuch über den Zeichen der Welt; solange ein Dialogfenster offen ist, ruht es dahinter.
    if (s.has_character() && !(interact_ && interact_->window_open())) {
        game_ui_->begin(r_.get(), fe_->ui_scale(r_->width(), r_->height()), in);
        book_.draw(*game_ui_, s.character());
        maps_.draw_world(*game_ui_, s, interact_.get(), gf.day_minutes);
    }
    game_ui_->begin(r_.get(), fe_->ui_scale(r_->width(), r_->height()), in);
    key_play_.draw(*game_ui_, s.data(), help_screen());
    saves_.picture().begin_frame(flow_.state());  // vor den Menüs: sie können noch in diesem Bild ins Spiel schalten
    draw_game_menu(in, gf.esc_used);
    if (s.has_character()) draw_game_cursor(in);
    draw_overlay(in);
    present_game(want_picture);
}

// Nacht und Verliesdunkel mit den Lichtquellen: einmal über die fertige Welt; alles Spätere (Namen, Schadenszahlen,
// Oberfläche, Menüs) bleibt hell.
void GameShell::draw_world(const scene::GunFx::Art& gun_art, std::vector<scene::SceneObject>& objects,
                           double day_minutes) {
    const Clock tr;
    scene_->render(view_, game_time_, objects);
    const int minute_of_day = int(day_minutes) % game::kMinutesPerDay;
    effects_.draw_before_light(gun_art, minute_of_day);
    std::vector<scene::LightSource> lights = scene_->lights();
    effects_.add_lights(lights);
    const scene::WorldLight light = scene::world_light(view_, *session_, lights, minute_of_day);
    scene::draw_world_light(*r_, view_, light);
    effects_.draw_after_light({*r_, *actor_models_, view_, cache_time_, *pages_, *lookup_}, light, minute_of_day,
                              game_time_);
    performance_.add_render(tr.seconds() * 1000.0);
}

void GameShell::draw_world_signs(const UiInput& in, bool over_ui) {
    game::GameSession& s = *session_;
    Ui& ui = *game_ui_;
    ui.begin(r_.get(), fe_->ui_scale(r_->width(), r_->height()), in);
    r_->set_filter(TextureFilter::Linear);
    if (in.mouse_x >= 0 && !interact_->window_open() && !over_ui) {
        game::CellPos hc;
        const bool hc_ok = game::screen_to_cell(s.terrain(), view_, in.mouse_x, in.mouse_y, s.game().hero().floor, hc);
        const uint32_t foe = combat_view_.pick_drawn(s, actors_->hits(), in.mouse_x, in.mouse_y);
        if (foe && s.has_combat()) s.combat().hover_ring(foe);
        hover_ = interact_view_.pick(*interact_, s, actors_->hits(), in.mouse_x, in.mouse_y, hc_ok ? &hc : nullptr, foe,
                                     manual() && window_->key_down(VK_MENU));
    } else {
        hover_ = InteractHover();
    }
    menu_play_.apply_loot_filter();
    interact_view_.world(ui, *interact_, s, view_, actors_->hits(), hover_, in);
}

// Spieloberfläche über der Welt, unter den Dialogfenstern der Interaktion.
void GameShell::draw_interface(const UiInput& in, double day_minutes) {
    game::GameSession& s = *session_;
    const game::Hero& hero = s.game().hero();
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

void GameShell::draw_dialogs(const UiInput& in, const GameFrame& gf) {
    game::GameSession& s = *session_;
    Ui& ui = *game_ui_;
    ui.begin(r_.get(), fe_->ui_scale(r_->width(), r_->height()), in);
    r_->set_filter(TextureFilter::Linear);
    UiInput below = in;
    if (menu_play_.is_open()) below = UiInput(), below.mouse_x = in.mouse_x, below.mouse_y = in.mouse_y;
    portal_view_.frame(ui, *interact_, s, view_, below);
    interact_view_.frame(ui, *interact_, s, actors_->hits(), below);
    if (hud_images_ && !menu_play_.is_open() && !interact_->window_open())
        draw_ground_tip(ui, *hud_images_, ground_compare_lines(*interact_, hover_, s, tip_compare_), in);
    if (menu_play_.is_open()) {
        menu_play_.draw_menu(ui, in, gf.menu_keys);
    }
    if (const auto f = saves_.take_failure()) achievements_.notify(save_failure_toast(*f, menu_play_.german()));
    achievements_.draw(ui, gf.dt);
}

// Menü im Spiel nach menus.md "The menu over a game (Esc)": Fenster mit fünf Zeilen; Optionen und Fenster der
// Spielstände öffnen als eigene Bildschirme über dem Spiel, danach geht es zum Menü bzw. ins Spiel zurück.
void GameShell::draw_game_menu(const UiInput& in, bool esc_used) {
    if (flow_.state() != State::GameMenu) {
        esc_sub_ = 0;
        return;
    }
    const UiInput menu_in = esc_used ? UiInput() : in;
    if (esc_sub_ == 0) {
        fe_->frame_esc_menu(r_.get(), r_->width(), r_->height(), menu_in, !interact_->window_open());
        return;
    }
    UiInput sub_in = in;
    if (esc_sub_ == 3 && key_play_.pressed(KeyAction::Options)) sub_in.key_escape = true;  // the key closes them again
    fe_->frame(r_.get(), r_->width(), r_->height(), sub_in);
    if (fe_->screen() == Screen::Main) {
        if (esc_sub_ != 1) flow_.resume();  // Zurück und Speichern schließen das Fenster, das Spiel geht weiter
        esc_sub_ = 0;
    }
}

hud::HelpScreen GameShell::help_screen() const {
    if (maps_.world_open()) return hud::HelpScreen::Map;
    if (interact_->mastering())
        return master_.page() == 0 ? hud::HelpScreen::ComboMaster : hud::HelpScreen::RuneExchange;
    if (interact_->trading()) return hud::HelpScreen::Trade;
    if (interact_->smithing()) return hud::HelpScreen::Smith;
    return hud_.inventory_open() ? hud::HelpScreen::Inventory : hud::HelpScreen::World;
}

void GameShell::draw_game_cursor(const UiInput& in) {
    game_ui_->begin(r_.get(), fe_->ui_scale(r_->width(), r_->height()), in);
    // Beim Verkaufsangebot ist der Zeiger leer, bis die Rückfrage beantwortet ist.
    // Ein Upgrade des Schmieds zeigt er selbst am Zeiger.
    if (!maps_.draw_cursor(*game_ui_, in.mouse_x, in.mouse_y) && !(interact_ && smith_.holding_upgrade(*interact_)))
        hud_.draw_cursor(*game_ui_, trade_.window().offering() ? nullptr : &session_->character(), in.mouse_x,
                         in.mouse_y);
}

void GameShell::present_game(bool want_picture) {
    Image capture;
    const Clock tp;
    r_->end_frame(shots_.empty() && !want_picture && !rec_due_ ? nullptr : &capture);
    if (want_picture) saves_.picture().take(now_, capture);
    performance_.add_present(tp.seconds() * 1000.0);
    if (!shots_.empty() && !capture.empty()) {
        const game::Hero& hero = session_->game().hero();
        log_line("Bild im Spiel: Zelle %d,%d Ebene %d, Zoom %.2f, %d Kreaturen und %d Objekte gezeichnet",
                 hero.cell_x(), hero.cell_y(), hero.floor, view_.zoom, actors_->stats().creatures,
                 actors_->stats().objects);
    }
    save_shots(capture);
    handle_frontend_events();  // nach end_frame: Anzeigeänderungen gehen nicht mitten im Bild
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
                cfg.survivors_heal = original_;
                cfg.region_kills_forget = original_;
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
    p.target = [this](const std::string& name, float& x, float& y) { return script_driver_.target(name, x, y); };
    p.over_pages = [this](float x, float y) {
        return fe_ && hud_.over_pages(fe_->ui_scale(r_->width(), r_->height()), x, y);
    };
    p.over_bar = [this](float x, float y) {
        return fe_ && hud_.over_bar(fe_->ui_scale(r_->width(), r_->height()), x, y);
    };
    pilot_ = std::make_unique<AutopilotHost>(auto_, std::move(p));
    saves_.set_dir(pilot_->save_dir());
}

void GameShell::performance_key() {
    if (!performance_.key(*window_)) return;
    keys_.edge(*window_, re::perf::kKey);  // used up: whatever else is bound to F11 sees no press
    store_performance_level();
}

void GameShell::store_performance_level() {
    UiSettings s = fe_->settings();
    s.performance_display = performance_.level();
    menu_play_.apply_menu_settings(s);
    menu_play_.reload(s);
}

void GameShell::draw_overlay(const UiInput& in) {
    if (!pilot_ || !(auto_.showcase || rec_)) return;
    game_ui_->begin(r_.get(), fe_->ui_scale(r_->width(), r_->height()), in);
    r_->set_filter(TextureFilter::Linear);
    pilot_->draw_overlay(*game_ui_, tempo_.speed());
}

int GameShell::run() {
    const bool fixed = start_run();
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
        const double run_seconds = fixed ? flow_ms / 1000.0 : now;
        if (opt_.quit_after > 0 && run_seconds > opt_.quit_after) break;
        handle_display_toggle();

        // Eingabe: Fenster, mit Testskript dessen Vorgaben.
        const State st = flow_.state();
        take_script_frame(now, flow_ms, st);
        const bool manual = this->manual();
        if (manual) performance_key();
        const FrameInput frame = input_.read({*window_, *r_, sf_, manual}, keys_, dt);
        shift_ = frame.shift;
        ctrl_ = frame.ctrl;
        const UiInput& in = frame.ui;
        if (!opt_.shot_path.empty() && !shot_done && run_seconds >= opt_.shot_at) {
            shots_.push_back(opt_.shot_path);
            shot_done = true;
        }
        choose_drawing(in, st, clock);
        if (st != State::Playing) performance_.restart_window();        // Messfenster nur über Spielbilder
        window_->set_mouse_capture(st == State::Playing && !auto_.on);  // nur im laufenden Spiel, nicht in Menüs
        frame_state(st, in, dt);
        if (st == State::Playing && session_)
            performance_.log_fps(
                now, frame_ms,
                {view_, *session_, *scene_, *actors_, *actor_models_, *lookup_, *item_pictures_, *window_, r_->name()});
        handle_requests();
        if (auto_.showcase) {
            const bool film = st == State::Logos || st == State::Movie;
            const double due = tempo_.wait_until(clock.seconds(), film, done_at_ >= 0);
            while (clock.seconds() < due) sleep_ms(1);
        }
        if (!opt_.shot_path.empty() && shot_done && shots_.empty() && opt_.quit_after <= 0 && !script_driver_.on() &&
            !pilot_)
            break;
    }
    return finish_run();
}

// Fenster, Ton, Menü und die Schalter der Befehlszeile. true: die Zeit läuft in festen Schritten.
bool GameShell::start_run() {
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
    script_driver_.read_args();
    PerformanceRun perf_run;
    perf_run.autopilot = auto_.on || rec_;
    perf_run.shot = !opt_.shot_path.empty();
    perf_run.script = script_driver_.on();
    performance_.open(perf_run, settings_, *r_, *net_);
    read_start_args();
    // Kopflos nur jedes 30. Bild und wo er hinsieht; die Aufnahme dazu jedes Videobild.
    if (auto_.on) turbo_ = auto_.showcase ? 1 : 30;
    menu_play_.init_menu(weather_arg_);
    const bool fixed = auto_.on || turbo_ > 1 || (script_driver_.on() && !arg_flag("-realtime"));
    tempo_ = flow::ShowcaseTempo(auto_.speed, auto_.sound);
    if (auto_.showcase && arg_flag("-showcase-sound") && !auto_.sound)
        log_line("Schaufenster: Ton nur bei Tempo 1, dieser Lauf bleibt stumm");
    flow_.start(!arg_flag("-no-logos"));
    start_from_args();
    handle_requests();
    return fixed;
}

int GameShell::finish_run() {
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

void GameShell::frame_state(State st, const UiInput& in, double dt) {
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
            break;
        case State::Quit:
            quit_ = true;
            break;
    }
}

void GameShell::read_start_args() {
    if (const char* t = arg_value("-turbo")) turbo_ = (std::max)(1, std::atoi(t));
    start_tp_ = arg_value("-tp");
    start_wear_ = arg_value("-wear");
    weather_arg_ = arg_value("-weather");
    if (const char* d = arg_value("-daytime")) {
        int h = 0, m = 0;
        if (std::sscanf(d, "%d:%d", &h, &m) == 2 && h >= 0 && h < 24 && m >= 0 && m < 60) day_start_ = h * 60 + m;
    }
}

// -class: gleich ins Spiel (ohne Menü), -uw: Unterwelt-Feldzug. Mehrspieler ohne Menü: -host [-session NAME]
// [-max-players N] oder -join HOST:PORT, Held mit -class (Vorgabe Seraphim), -uw, -difficulty.
void GameShell::start_from_args() {
    const bool host_arg = arg_flag("-host");
    const char* join_arg = arg_value("-join");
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
        return;
    }
    if (const char* cls = arg_value("-class")) {
        flow_.take_requests();
        flow_.start(false);
        game::HeroChoice h;
        h.hero_class = uint32_t(std::atoi(cls));
        h.underworld = arg_flag("-uw");
        flow_.start_game(h);
    }
    const std::string from_slot = std::to_string(kFromSlot);
    if (const char* slot = pilot_ && !auto_.from.empty() ? from_slot.c_str() : arg_value("-load")) {
        flow_.take_requests();
        flow_.start(false);
        begin_load(std::atoi(slot));
    }
}

void GameShell::handle_display_toggle() {
    if (auto_.on) {
        window_->take_fullscreen_toggle();  // Alt+Enter wirkungslos
        return;
    }
    if (!display_->handle_toggle(*window_, *r_) || !fe_) return;
    // Alt+Enter merkt sich den Modus wie die Optionen (sacred.ini), damit der nächste Start so beginnt.
    UiSettings s = fe_->settings();
    s.mode = r_->display().mode;
    fe_->set_settings(s);
    if (settings_file_allowed() && !save_settings(ini_, s))
        log_line("Sitzung: Anzeigemodus nicht gespeichert (%s)", ini_.c_str());
}

// Die Eingaben des Autopiloten oder des Testskripts für dieses Bild in sf_.
void GameShell::take_script_frame(double now, double flow_ms, State st) {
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
    } else if (script_driver_.on()) {
        sf_ = script_driver_.frame(flow_ms, flow::state_name(st));
        for (const std::string& p : sf_.shots) shots_.push_back(p);
        if (sf_.quit) quit_ = true;
    }
}

// Zeitraffer: Bilder mit Eingaben zeichnen immer, Dialogfenster werten Klicks beim Zeichnen aus.
void GameShell::choose_drawing(const UiInput& in, State st, const Clock& clock) {
    const bool film = st == State::Logos || st == State::Movie;
    const bool input = in.mouse_down || in.mouse_released || in.key_enter || in.key_escape || !in.typed.empty() ||
                       menu_play_.is_open();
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
