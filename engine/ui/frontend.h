#pragma once
// Menüs vor dem Spiel (Meilenstein 10, erster Teil): Hauptmenü mit Untermenüs, Heldenwahl, Ladebildschirm,
// Optionen, Abspann und die Abfrage vor dem Beenden. Ein Zustandsautomat im Sofortmodus (ui.h): frame()
// wertet je Bild die Eingabe aus und zeichnet; ohne Renderer und ohne Grafik (FrontendAssets) läuft nur
// der Ablauf, so prüft tests/test_ui.cpp die Zustandswechsel ohne Fenster.
//
// Lage, Texte und Verhalten nach OpenSacred docs/re/menus.md (dort an der GOG-Exe gelesen und gesehen);
// Einzelheiten und Herkunft jeder Zahl in docs/module-ui.md.
//
// Zwei Ansichten: Look::Sacred zeigt die Bilder des ersten Spiels (GUI_OPTION1..12, GUI_CHAR_01..12,
// loading0/1.bmp), Look::Underworld die des Addons (GUI_UW_OPTION1..12, GUI_UW_CHAR_01..12, LoadingUW00/01.bmp),
// die das Original 2.28 immer zeigt (menus.md "The main menu").
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "gfx/types.h"
#include "gfx/viewport.h"
#include "ui/hero_figures.h"
#include "ui/menu_fx.h"
#include "ui/menu_water.h"
#include "ui/settings.h"
#include "ui/ui.h"

namespace sacred {

class Renderer;
class TextTable;
class HeroTemplate;
struct HeroSave;
class WeaponTable;
class ItemTable;
class FrontendAssets;

enum class Screen : uint8_t { Main, Multiplayer, Extras, Hero, Loading, Options, Credits, MpMenu, Saves };
enum class Look : uint8_t { Sacred, Underworld };

const char* screen_name(Screen s);
// "main", "hero", "loading", "options", "credits", "extras", "multiplayer"; false wenn unbekannt.
bool parse_screen(const std::string& s, Screen* out);

// Eine Sitzung in der Spielsuche (Paket net, docs/module-net.md); nur Anzeige, gefüllt von der Anwendung.
struct SessionRow {
    std::string name;
    std::string address;  // "a.b.c.d:port" des Hosts
    int players = 0, max_players = 0;
    bool underworld = false;
    int difficulty = 0;
    int ping_ms = -1;         // < 0: unbekannt
    bool compatible = true;   // gleicher Engine-Stand und gleiche Mods
    uint32_t listing_id = 0;  // Kennung beim Master (Vermittlung beim Beitreten)
};

// Mehrspieler-Wahl, die mit StartGame kommt.
struct MultiplayerChoice {
    enum class Mode : uint8_t { None, Host, Join };
    Mode mode = Mode::None;
    std::string address;       // Join: Host "ip:port"
    uint32_t listing_id = 0;   // Join aus der Liste
    std::string session_name;  // Host
    int max_players = 4;       // Host, mit sich selbst
    std::string player_name;   // eigener Name im Mehrspieler
};

// Ein Spielstand in der Liste (Fenster der Spielstände, saves_screen.cpp); von der Anwendung gefüllt.
struct SaveInfo {
    int slot = 0;  // 0 Schnellspeicher, 1.. Spielstände der Liste (Originalstände: flow/save_store.h)
    std::string name, file, date;
    Image picture;           // 128 x 96, leer: keins
    bool quick = false;      // steht im Kasten des Schnellspeichers, auch mit anderem Platz
    bool read_only = false;  // Spielstand des Originals: nicht löschen, nicht überschreiben
};

struct FrontendEvent {
    enum class Kind : uint8_t {
        Quit,             // Programm beenden
        PlaySound,        // id aus sound.pak, pan -1..1
        StopVoice,        // Vorstellung der Heldenwahl beenden
        PlayMusic,        // name: Datei unter mp3/ ohne Endung
        PreviewSound,     // apply audio settings without saving
        ApplySettings,    // settings übernehmen (Optionen, OK) und speichern
        StartGame,        // hero_class, difficulty, name, multiplayer
        RefreshSessions,  // Spielsuche: Liste beim Master neu anfordern
        PlayMovie,        // id: Film wie MovieCue (Extras: 1 Intro, 12 Unterwelt-Intro)
        SaveGame,         // Fenster der Spielstände: id = Platz (0 Schnellspeicher, 1.. Liste, -1 erster freier), name
        LoadGame,         // id = Platz
        DeleteSave,       // id = Platz
        RefreshSaves,     // Liste der Spielstände neu lesen
        ToMainMenu,       // Menü im Spiel: Abfrage bestätigt, zurück ins Hauptmenü
        EscOptions,       // Menü im Spiel: Optionen
        EscSave,          // Menü im Spiel: Spiel speichern
        EscContinue,      // Menü im Spiel: weiter
    };
    Kind kind = Kind::Quit;
    uint32_t id = 0;
    float pan = 0;
    std::string name;
    UiSettings settings;
    uint32_t hero_class = 0;
    int difficulty = 0;
    bool underworld_campaign = false;  // StartGame: Unterwelt-Feldzug (Erweiterung Paket flow)
    std::string hero_file;             // StartGame aus der Charakterliste: die Heldendatei
    MultiplayerChoice multiplayer;     // StartGame: Mehrspieler (Paket net)
};

// Daten ohne Grafik (dürfen fehlen: dann leere Texte, keine Werte).
struct FrontendData {
    const TextTable* texts = nullptr;
    const std::vector<HeroTemplate>* heroes = nullptr;
    const std::vector<HeroSave>* hero_saves = nullptr;  // Helden der Charakterliste (gamedata/hero_save.h)
    const WeaponTable* weapons = nullptr;               // für deren Haltung (Waffenart), mit items
    const ItemTable* items = nullptr;
    std::string credits;       // Inhalt von credits2.txt
    bool violence_row = true;  // original_shows_violence der Settings.cfg im Spielordner
};

// Ein Eintrag eines Text-Menüs (Hauptmenü, Untermenüs).
struct MenuEntry {
    std::string key;     // Textschlüssel in global.res ("UI_..." oder Zahl)
    float center_y = 0;  // Mitte der Zeile, virtuell
    bool enabled = true;
};

// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding): Felder nach Aufgabe gruppiert, es gibt nur eine Instanz.
class Frontend {
public:
    Frontend(Look look, FontCache& fonts, const FrontendData& data);
    ~Frontend();

    // Grafik (Texturen, Wasser, Figuren); nullptr = nur Ablauf.
    void set_assets(FrontendAssets* assets);
    Look look() const { return look_; }

    void set_settings(const UiSettings& s);
    const UiSettings& settings() const { return settings_; }
    // Angaben für die Optionsseite (Renderer, aktuelle Größe), nur Anzeige.
    void set_display_info(const std::string& info) { display_info_ = info; }

    void open(Screen s);
    Screen screen() const { return screen_; }
    // Fenster der Spielstände (menus.md "The saves' window"): in_game = Speichern und Laden, sonst nur Laden aus dem
    // Hauptmenü. saves: Schnellspeicher (slot 0) und Liste, sortiert; die Anwendung füllt sie auf RefreshSaves.
    void open_saves(bool in_game);
    void set_saves(std::vector<SaveInfo> saves);
    bool saves_in_game() const { return saves_in_game_; }
    // Neue Spielsitzung: die Namensfelder des Fensters beginnen leer (das Original legt das Fenster neu an).
    void new_game_session();
    // Inhalt des Namensfelds der Zeile 1..3 im Spiel (für Tests).
    const std::string& save_name_field(int row) const { return save_edit_[row >= 1 && row <= 3 ? row : 0]; }
    // Gruppe des Fensters: 0 Schnellspeicher, 1..3 Zeile der Liste (für Tests und Testskripte).
    static RectF saves_group_rect(int g) {
        return g <= 0 ? RectF{48, 48, 672, 128} : RectF{48, g == 1 ? 304.0f : (g == 2 ? 439.0f : 575.0f), 672, 112};
    }
    static RectF saves_save_rect() { return RectF{820, 352, 92, 32}; }
    static RectF saves_load_rect() { return RectF{820, 288, 92, 32}; }
    // Menü im Spiel (Esc, menus.md "The menu over a game"): Fenster (380, 284) 264 x 200 mit fünf Zeilen; save_enabled
    // false: "Spiel speichern" rot. Zeichnet über die Welt; Wahl kommt als Ereignis (EscOptions, EscSave, EscContinue,
    // ToMainMenu nach der Abfrage).
    void frame_esc_menu(Renderer* r, int screen_w, int screen_h, const UiInput& in, bool save_enabled);
    bool quit_dialog_open() const { return quit_dialog_; }
    // Öffnet die Abfrage vor dem Beenden (wie Esc im Hauptmenü), question 1..8.
    void open_quit_dialog(int question = 1) {
        quit_dialog_ = true;
        quit_fresh_ = true;
        quit_question_ = question < 1 || question > 8 ? 1 : question;
    }

    // Ein Bild: Eingabe auswerten und (mit Renderer) zeichnen. screen_w/h: Größe des Bildspeichers.
    void frame(Renderer* r, int screen_w, int screen_h, const UiInput& in);
    std::vector<FrontendEvent> take_events();
    // Requests from the in-game menu go through the same application handlers as the original frontend.
    void request_apply_settings(const UiSettings& s);
    void request_quick_slot(bool load);

    UiScale ui_scale(int screen_w, int screen_h) const;
    const std::string& hero_name() const { return hero_name_; }
    // Tastatur ins Namensfeld (engine/ui/hero_name.cpp); öffentlich für den Test.
    void edit_hero_name(const UiInput& in);

    // Heldenwahl.
    bool hero_underworld() const { return hero_uw_; }
    const std::vector<FigureDef>& figures() const;
    // Öffnet die Heldenwahl: gold = acht Figuren auf GUI_UW_CHAR (Tabelle der Exe), sonst die sechs des ersten
    // Spiels; reflection = Spiegelbild im Wasser (Ancaria-Feldzug ja, Unterwelt-Feldzug nein).
    void open_hero(bool gold, bool reflection = true);
    // Charakterliste des Unterwelt-Feldzugs (hero_list_screen.cpp): gespeicherte Helden auf den acht Sockeln;
    // figures() nennt dann die Sockel, hero_chosen() den Platz.
    void open_hero_list();
    bool hero_list() const { return hero_list_; }
    int hero_chosen() const { return chosen_; }
    void choose_hero(int index);  // -1: keine Wahl
    int hero_hovered() const { return hovered_figure_; }
    int difficulty() const { return difficulty_; }
    // Ladebildschirm.
    void set_loading_progress(float p) { progress_ = p; }
    // Menümusik erneut anfordern (nach einem Film aus den Extras).
    void request_music();
    // Schrittname mitten im Balken (Original: UI_SetLoadingProgress 0x75B2E0, z. B. "TypeManager", "Scripts").
    void set_loading_step(const std::string& s) { loading_step_ = s; }
    const std::string& loading_step() const { return loading_step_; }
    float loading_progress() const { return progress_; }
    int loading_image() const { return loading_image_; }
    void set_loading_image(int i) { loading_image_ = i; }

    // Layout (virtuell) für Tests und die Prüfansicht.
    const std::vector<MenuEntry>& menu_entries(Screen s) const;
    static RectF menu_entry_rect(const MenuEntry& e);
    static RectF hero_back_rect() { return RectF{368, 698, 96, 37}; }
    static RectF hero_start_rect() { return RectF{560, 698, 96, 37}; }
    static RectF hero_import_rect() { return RectF{448, 646, 128, 37}; }
    static RectF options_ok_rect() { return RectF{804, 644, 95, 37}; }
    static RectF options_cancel_rect() { return RectF{604, 644, 95, 37}; }
    static RectF credits_cancel_rect() { return RectF{844, 704, 76, 37}; }
    // Abfrage (0x7208F0, Art 3): erster Knopf ab x + 64 des Fensters (320, 320) 384 x 128, zweiter endet bei x + w -
    // 64, Zeile y + h - 24; Breite 76 und Höhe 37 aus dem Mittelstück 281. Mitten (422, 442) und (602, 442).
    static RectF quit_ok_rect() { return RectF{384, 424, 76, 37}; }
    static RectF quit_cancel_rect() { return RectF{564, 424, 76, 37}; }
    // Optionen: Steuerelemente (für Tests).
    static RectF options_resolution_bar() { return RectF{300, 66, 110, 37}; }
    static RectF options_mode_bar() { return RectF{300, 106, 110, 37}; }
    static RectF options_vsync_tick() { return RectF{416, 146, 35, 36}; }
    static RectF options_skip_intro_tick() { return RectF{416, 226, 35, 36}; }
    static RectF options_scale_bar() { return RectF{300, 186, 110, 37}; }
    // Eigene Seite "Anzeige" (Auflösung, Modus, VSync, Oberflächengröße): im Original gibt es dafür keinen Platz,
    // der Knopf liegt unter dem Fenster und fehlt im Original-Modus.
    static RectF options_display_rect() { return RectF{120, 722, 160, 37}; }
    bool options_display_page() const { return opt_display_; }
    void set_original_mode(bool on) { original_mode_ = on; }
    bool original_mode() const { return original_mode_; }
    const UiSettings& options_edit() const { return edit_; }

    // Text nach Schlüssel ("UI_..." oder Zahl), leer ohne global.res.
    std::string text(const std::string& key) const;

    // Spielsuche (Screen::Multiplayer, Paket net, engine/ui/net_screens.cpp).
    enum class NetPanel : uint8_t { List, Create, Direct };
    void set_sessions(const std::vector<SessionRow>& rows);
    const std::vector<SessionRow>& sessions() const { return sessions_; }
    void set_net_status(const std::string& s) { net_status_ = s; }
    const std::string& net_status() const { return net_status_; }
    // Zeile über der Liste, z. B. "Master-Server: host:port" oder "noch nicht festgelegt".
    void set_master_label(const std::string& s) { master_label_ = s; }
    void set_player_name(const std::string& s) { player_name_ = s; }
    const std::string& player_name() const { return player_name_; }
    NetPanel net_panel() const { return net_panel_; }
    void open_net_panel(NetPanel p);
    int selected_session() const { return session_sel_; }
    void select_session(int i) { session_sel_ = i >= 0 && size_t(i) < sessions_.size() ? i : -1; }
    const MultiplayerChoice& pending_multiplayer() const { return mp_pending_; }
    // Eingaben der Felder (für Tests und Testskripte).
    std::string& create_name() { return create_name_; }
    std::string& direct_address() { return direct_addr_; }
    static RectF mp_row_rect(int i) { return RectF{72, 124 + 26.0f * float(i), 880, 26}; }
    static RectF mp_refresh_rect() { return RectF{150, 640, 150, 37}; }
    static RectF mp_direct_rect() { return RectF{437, 640, 150, 37}; }
    static RectF mp_create_rect() { return RectF{724, 640, 150, 37}; }
    static RectF mp_back_rect() { return RectF{368, 698, 96, 37}; }
    static RectF mp_join_rect() { return RectF{560, 698, 96, 37}; }
    static RectF mp_panel_cancel_rect() { return RectF{316, 460, 128, 37}; }
    static RectF mp_panel_ok_rect() { return RectF{580, 460, 128, 37}; }
    static RectF mp_create_max_bar() { return RectF{440, 298, 128, 37}; }
    static RectF mp_create_campaign_bar() { return RectF{440, 344, 160, 37}; }
    static RectF mp_create_difficulty_bar() { return RectF{440, 390, 128, 37}; }
    static constexpr int kMpVisibleRows = 12;

private:
    void emit(const FrontendEvent& e) { events_.push_back(e); }
    void frame_menu(Ui& ui, Screen s);
    void frame_hero(Ui& ui);
    void frame_hero_list(Ui& ui);
    void draw_saved_label(Ui& ui, int slot);
    const HeroSave* saved_hero(int slot) const;
    // Gemeinsam für Heldenwahl und Charakterliste: Tropfen, Wasser mit Bild, Tafel unten.
    void choice_drips(Ui& ui);
    void draw_choice_background(Ui& ui);
    void draw_choice_panel(Ui& ui);
    void frame_loading(Ui& ui);
    void frame_options(Ui& ui);
    void frame_credits(Ui& ui);
    void frame_quit_dialog(Ui& ui);
    void frame_multiplayer(Ui& ui);
    void frame_net_panel(Ui& ui);
    void start_multiplayer_hero(const MultiplayerChoice& c, bool underworld);
    void activate(Screen s, size_t index);
    void draw_background(Ui& ui, int which);
    void draw_hero_info(Ui& ui, int figure);
    void build_credits();
    std::vector<MenuEntry> mp_menu_;
    const HeroTemplate* hero_template(uint32_t hero_class) const;

    Look look_;
    FontCache& fonts_;
    FrontendData data_;
    FrontendAssets* assets_ = nullptr;
    std::unique_ptr<Ui> ui_;
    std::unique_ptr<Ui> dialog_ui_;  // eigene Druckverfolgung der Abfrage über dem Bildschirm
    UiSettings settings_;
    UiSettings edit_;
    std::string display_info_;
    Screen screen_ = Screen::Main;
    std::vector<FrontendEvent> events_;
    double clock_ = 0;
    double screen_since_ = 0;
    int selected_ = -1;  // Tastaturwahl im Menü
    MenuFx fx_;          // Effekt-Texturen der Einträge (cUI_StaticText64FX, ui/menu_fx.h)
    bool fx_loaded_ = false;
    bool kb_sel_ = false;         // Wahl zuletzt mit den Pfeiltasten
    std::vector<float> fx_glow_;  // Wert g je Eintrag (Durchgang 4)
    bool quit_dialog_ = false;
    bool quit_fresh_ = false;  // Abfrage in diesem Bild geöffnet (Esc nicht doppelt auswerten)
    int quit_question_ = 1;
    uint32_t rng_ = 0x5ac7ed;
    float last_scale_ = 0;
    // Heldenwahl
    bool hero_uw_ = false;
    bool hero_ref_ = true;
    std::vector<FigureDef> figures_sacred_, figures_gold_;
    bool hero_list_ = false;
    int chosen_ = -1;
    // Heldenname im Namensfeld: Vorgabe der Klasse, bei jeder Wahl einer anderen Figur wieder.
    std::string hero_name_;
    int hero_name_for_ = -1;
    int hovered_figure_ = -1;
    double hover_since_ = 0;
    bool voice_playing_ = false;
    int difficulty_ = 0;
    // Laden
    float progress_ = 0;
    // 0 und 1 loading0/1.bmp, 2 loadgame.bmp. Vorgabe 0: das Original nimmt beim Start (GFXSTARTUP) und beim neuen
    // Spiel (GFXLOADING) PAK\LOADING0.BMP, loadgame.bmp nur beim Laden eines Spielstands (0x81884B, 0x61BB89).
    int loading_image_ = 0;
    std::string loading_step_;
    TextureId bar_tex_ = 0;
    int bar_fill_ = -1;
    std::string bar_step_;
    // Optionen
    int combo_res_ = 0, combo_mode_ = 0, combo_scale_ = 0;
    bool opt_display_ = false;    // Seite "Anzeige" statt der sechs Kästen des Originals
    bool original_mode_ = false;  // blendet die eigenen Ergänzungen aus (docs/plan.md, Original-Modus)
    void frame_options_boxes(Ui& ui);
    void preview_sound();
    void frame_saves(Ui& ui);
    void draw_saves_frames(Ui& ui, bool has_quick) const;
    void draw_save_group(Ui& ui, int g, const SaveInfo* s, const std::string& empty);
    void draw_save_picture(Ui& ui, float py, const SaveInfo* s);
    std::string save_field_text(int g, int f, const SaveInfo* s, const std::string& empty) const;
    void draw_save_field(Ui& ui, int g, int f, std::string value) const;
    static void draw_save_corners(Ui& ui, int g);
    void frame_saves_scroll(Ui& ui, size_t rows, int max_scroll);
    void frame_saves_buttons(Ui& ui, const SaveInfo* sel, const std::string& row_name, const std::string& empty);
    void save_in_row(const SaveInfo* sel, const std::string& empty);
    void ensure_fx(Ui& ui);
    enum class BusyAction : uint8_t { Quit, ToMainMenu, SaveOverwrite, LoadSure, EraseSave };
    void open_busy(BusyAction a, const std::string& key, int slot = 0);
    BusyAction busy_action_ = BusyAction::Quit;
    std::string busy_key_;  // Textschlüssel der Frage, leer: eine der acht Beenden-Fragen
    int busy_slot_ = 0;
    std::string busy_name_;  // SaveOverwrite: Name des Spielstands
    // Fenster der Spielstände
    std::vector<SaveInfo> saves_;
    bool saves_in_game_ = false;
    int saves_sel_ = 1;               // 0 Schnellspeicher, 1..3 Zeile der Liste (auf dem Schirm)
    int saves_scroll_ = 0;            // erste sichtbare Zeile der Liste
    std::string save_edit_[4];        // Namensfelder der Zeilen 1..3 im Spiel (0 unbenutzt)
    bool save_edit_refresh_ = false;  // Druck oder Rollen: die gewählte Zeile holt ihren Namen neu
    std::map<int, TextureId> save_pics_;
    void frame_options_display(Ui& ui);
    // Abspann
    struct CreditLine {
        std::string text;
        bool heading = false;
    };
    std::vector<CreditLine> credits_;
    double credits_start_ = 0;
    // Wasser je Bildschirm
    MenuWater water_main_, water_choice_;
    std::vector<MenuEntry> main_, extras_;
    // Spielsuche
    std::vector<SessionRow> sessions_;
    std::string net_status_, master_label_, player_name_;
    int session_sel_ = -1;
    int session_scroll_ = 0;
    NetPanel net_panel_ = NetPanel::List;
    std::string create_name_ = "Sacred", direct_addr_;
    int create_max_ = 2;  // Eintrag der Klappliste: 2 + Eintrag Spieler (Vorgabe 4)
    int create_campaign_ = 0, create_difficulty_ = 0;
    MultiplayerChoice mp_pending_;  // gewählt, wartet auf die Heldenwahl
    double last_row_click_ = -1;
};

// Auflösungen der Optionsseite und Werte der Oberflächengröße (eigene Festlegung).
const std::vector<std::pair<int, int>>& option_resolutions();
struct UiScaleChoice {
    float max_scale;
    bool integer;
    const char* label;
};
const std::vector<UiScaleChoice>& option_ui_scales();

}  // namespace sacred
