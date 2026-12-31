#include "ui/frontend.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "gamedata/hero_template.h"
#include "gamedata/text.h"
#include "gfx/renderer.h"
#include "ui/frontend_assets.h"
#include "ui/loading_bar.h"
#include "ui/widgets.h"

namespace sacred {
namespace {

// Kennungen der Bausteine (für die Druckverfolgung in Ui).
enum WidgetId : int {
    kIdMenuBase = 100,
    kIdHeroBack = 200,
    kIdHeroStart,
    kIdHeroImport,
    kIdHeroDifficulty,
    kIdOptOk = 300,
    kIdOptCancel,
    kIdOptRes,
    kIdOptMode,
    kIdOptVsync,
    kIdOptScale,
    kIdOptMusic,
    kIdOptDisplay,
    kIdOptSkipIntro,
    kIdOptCtl = 320,  // die Steuerelemente des Optionsfensters: kIdOptCtl + laufende Nummer
    kIdCreditsCancel = 400,
    kIdQuitOk = 500,
    kIdQuitCancel,
};

// Farben der Figuren der Heldenwahl über dem Bild des Software-Rasterers (siehe frame_hero).

bool is_number(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s)
        if (c < '0' || c > '9') return false;
    return true;
}

void quad_uv(Renderer* r, TextureId tex, const RectF& s, float u0, float v0, float u1, float v1, uint32_t color,
             bool rotate = false) {
    if (!r) return;
    Vertex q[4];
    const float xs[4] = {s.x, s.x + s.w, s.x + s.w, s.x}, ys[4] = {s.y, s.y, s.y + s.h, s.y + s.h};
    // rotate: u läuft senkrecht (von oben nach unten), v waagerecht.
    const float us[4] = {u0, rotate ? u0 : u1, u1, rotate ? u1 : u0};
    const float vs[4] = {v0, rotate ? v1 : v0, v1, rotate ? v0 : v1};
    for (int i = 0; i < 4; ++i) {
        q[i].x = xs[i];
        q[i].y = ys[i];
        q[i].z = 0;
        q[i].u = us[i];
        q[i].v = vs[i];
        q[i].color = color;
    }
    const Vertex t[6] = {q[0], q[1], q[2], q[0], q[2], q[3]};
    r->draw_triangles(tex, t, 6, BlendMode::Alpha, DepthMode::Off);
}

// Weicher Schatten um das 4:3-Bild `area` (Breite sw): Bänder an den Seiten mit Rand, Viertelkreise in den Ecken,
// wo beide Achsen Rand haben.
void draw_area_shadow(Renderer* r, FrontendAssets& assets, const RectF& area, float sw) {
    const uint32_t c = 0xd0ffffffu;
    const bool sides = area.x > 0.5f, rows = area.y > 0.5f;
    if (sides) {
        quad_uv(r, assets.edge(), RectF{area.x - sw, area.y, sw, area.h}, 1, 0, 0, 1, c);
        quad_uv(r, assets.edge(), RectF{area.x + area.w, area.y, sw, area.h}, 0, 0, 1, 1, c);
    }
    if (rows) {
        quad_uv(r, assets.edge(), RectF{area.x, area.y - sw, area.w, sw}, 1, 0, 0, 1, c, true);
        quad_uv(r, assets.edge(), RectF{area.x, area.y + area.h, area.w, sw}, 0, 0, 1, 1, c, true);
    }
    if (sides && rows) {
        quad_uv(r, assets.corner(), RectF{area.x - sw, area.y - sw, sw, sw}, 1, 1, 0, 0, c);
        quad_uv(r, assets.corner(), RectF{area.x + area.w, area.y - sw, sw, sw}, 0, 1, 1, 0, c);
        quad_uv(r, assets.corner(), RectF{area.x - sw, area.y + area.h, sw, sw}, 1, 0, 0, 1, c);
        quad_uv(r, assets.corner(), RectF{area.x + area.w, area.y + area.h, sw, sw}, 0, 0, 1, 1, c);
    }
}

}  // namespace

const char* screen_name(Screen s) {
    switch (s) {
        case Screen::Main:
            return "main";
        case Screen::Multiplayer:
            return "multiplayer";
        case Screen::Extras:
            return "extras";
        case Screen::Hero:
            return "hero";
        case Screen::Loading:
            return "loading";
        case Screen::Options:
            return "options";
        case Screen::Credits:
            return "credits";
        case Screen::MpMenu:
            return "mpmenu";
        case Screen::Saves:
            return "saves";
    }
    return "?";
}

bool parse_screen(const std::string& s, Screen* out) {
    const Screen all[] = {Screen::Main,    Screen::Multiplayer, Screen::Extras, Screen::Hero, Screen::Loading,
                          Screen::Options, Screen::Credits,     Screen::MpMenu, Screen::Saves};
    for (Screen x : all)
        if (s == screen_name(x)) {
            *out = x;
            return true;
        }
    return false;
}

const std::vector<std::pair<int, int>>& option_resolutions() {
    static const std::vector<std::pair<int, int>> r = {{1024, 768},  {1280, 720},  {1280, 1024}, {1366, 768},
                                                       {1600, 900},  {1920, 1080}, {1920, 1200}, {2560, 1080},
                                                       {2560, 1440}, {3440, 1440}, {3840, 2160}};
    return r;
}

const std::vector<UiScaleChoice>& option_ui_scales() {
    static const std::vector<UiScaleChoice> c = {
        {0, false, "auto"}, {0, true, "auto (ganzzahlig)"}, {1, false, "1x"}, {1.5f, false, "1,5x"}, {2, false, "2x"}};
    return c;
}

Frontend::Frontend(Look look, FontCache& fonts, const FrontendData& data)
    : look_(look),
      fonts_(fonts),
      data_(data),
      ui_(std::make_unique<Ui>(fonts)),
      dialog_ui_(std::make_unique<Ui>(fonts)),
      water_main_(7),
      water_choice_(11) {
    water_main_.set_camera(water_camera_main());
    water_choice_.set_camera(water_camera_choice());
    figures_sacred_ = figures_sacred();
    figures_gold_ = figures_gold();
    // Hauptmenü (OpenSacred menus.md "The main menu"): Spalte um 512, Zeilenmitten 287 bis 511 im Abstand 32,
    // Zeile 479 leer. Spielstand laden ist im Original auch ohne Spielstände wählbar (Orakel slice1a/p02-menu); das
    // Fenster der Spielstände kommt mit S7 (docs/plan.md), bis dahin bewirkt der Klick nichts.
    main_ = {{"UI_MAINMENU_CAMPAIGN_SACRED", 287, true},
             {"UI_MAINMENU_CAMPAIGN_ADDON", 319, true},
             {"1042", 351, true},   // Mehrspieler
             {"1043", 383, true},   // Optionen
             {"1045", 415, true},   // Spiel laden
             {"1044", 447, true},   // Extras
             {"1046", 511, true}};  // Beenden
    // Untermenüs im Raster des Hauptmenüs (Zeilenmitten ab 287 im Abstand 32), am Orakel gemessen (menus/m02, m04;
    // die Zeilen 276, 309, ... in menus.md sind die Oberkanten der Schrift): Extras 287, 319, 351 und Zurück 415.
    // Die beiden Filme spielt die Sitzung (FrontendEvent::PlayMovie), danach geht es hierher zurück (menus.md: "Each
    // movie's row plays it"). Das Untermenü Mehrspieler des Originals (LAN, geschlossenes und offenes
    // Internet, menus.md) ersetzt die eigene Spielsuche (Paket net, engine/ui/net_screens.cpp).
    extras_ = {{"UI_MAIN_CREDITS", 287, true},
               {"UI_MAIN_INTRO", 319, true},
               {"UI_MAIN_INTRO_UW", 351, true},
               {"UI_NET_BACK", 415, true}};
    // Untermenü Mehrspieler: 319, 351, 383 und Zurück 447.
    mp_menu_ = {{"UI_MAIN_LAN2", 319, true},
                {"UI_MAIN_INET_CLOSED", 351, true},
                {"UI_NET_OPENNET", 383, true},
                {"UI_NET_BACK", 447, true}};
    build_credits();
    // Menümusik: das Original spielt SOUND_FX_MENU_ADDON (6700, mp3/MENU_ADDON.mp3) in Schleife; MUSIC_MENU
    // (6506) spielt dort kein Code (menus.md "The sound"). Die Ansicht des ersten Spiels nimmt MUSIC_MENU
    // (eigene Festlegung, nach dem Namen vermutet).
    request_music();
}

Frontend::~Frontend() = default;

void Frontend::set_assets(FrontendAssets* assets) {
    assets_ = assets;
    ui_->set_images(assets ? &assets->images() : nullptr);
    dialog_ui_->set_images(assets ? &assets->images() : nullptr);
}

void Frontend::set_settings(const UiSettings& s) {
    settings_ = s;
    edit_ = s;
}

std::string Frontend::text(const std::string& key) const {
    if (!data_.texts) return key;
    const std::string t = is_number(key) ? data_.texts->text_by_number(uint32_t(std::strtoul(key.c_str(), nullptr, 10)))
                                         : data_.texts->text_by_name(key);
    return t.empty() ? key : t;
}

UiScale Frontend::ui_scale(int w, int h) const {
    return make_ui_scale(w, h, 1024, 768, settings_.ui_integer, settings_.ui_scale);
}

const std::vector<FigureDef>& Frontend::figures() const {
    return hero_uw_ ? figures_gold_ : figures_sacred_;
}

void Frontend::choose_hero(int index) {
    chosen_ = (index >= 0 && size_t(index) < figures().size()) ? index : -1;
    hero_name_for_ = -1;
    difficulty_ = 0;
}

const std::vector<MenuEntry>& Frontend::menu_entries(Screen s) const {
    static const std::vector<MenuEntry> none;
    if (s == Screen::Multiplayer) return none;  // Spielsuche statt Textmenü
    if (s == Screen::Extras) return extras_;
    if (s == Screen::MpMenu) return mp_menu_;
    return main_;
}

RectF Frontend::menu_entry_rect(const MenuEntry& e) {
    // Trefferfläche eigene Festlegung (die des Originals ist nicht gelesen): 320 breit, 32 hoch, mittig.
    return RectF{352, e.center_y - 16, 320, 32};
}

void Frontend::open_hero(bool gold, bool reflection) {
    hero_uw_ = gold;
    hero_ref_ = reflection;
    hero_list_ = false;
    chosen_ = -1;
    hero_name_for_ = -1;
    hovered_figure_ = -1;
    difficulty_ = 0;
    open(Screen::Hero);
}

void Frontend::open(Screen s) {
    if (voice_playing_) {
        FrontendEvent e;
        e.kind = FrontendEvent::Kind::StopVoice;
        emit(e);
        voice_playing_ = false;
    }
    if (s == Screen::Options) {
        opt_display_ = false;
        edit_ = settings_;
        const auto& res = option_resolutions();
        combo_res_ = -1;
        for (size_t i = 0; i < res.size(); ++i)
            if (res[i].first == edit_.width && res[i].second == edit_.height) combo_res_ = int(i);
        if (combo_res_ < 0) combo_res_ = 5;  // 1920x1080 als Vorschlag
        combo_mode_ = int(edit_.mode);
        combo_scale_ = 0;
        const auto& sc = option_ui_scales();
        for (size_t i = 0; i < sc.size(); ++i)
            if (sc[i].max_scale == edit_.ui_scale && sc[i].integer == edit_.ui_integer) combo_scale_ = int(i);
    }
    if (s == Screen::Credits) credits_start_ = clock_;
    if (s == Screen::Multiplayer) {
        if (screen_ != Screen::Multiplayer) net_panel_ = NetPanel::List;
        FrontendEvent e;
        e.kind = FrontendEvent::Kind::RefreshSessions;
        emit(e);
    }
    if (s == Screen::Main) mp_pending_ = MultiplayerChoice();
    if (s == Screen::Hero && screen_ != Screen::Hero && chosen_ >= 0 && size_t(chosen_) >= figures().size())
        chosen_ = -1;
    screen_ = s;
    screen_since_ = clock_;
    selected_ = -1;
    ui_->set_popup(0);
}

void Frontend::request_apply_settings(const UiSettings& s) {
    FrontendEvent e;
    e.kind = FrontendEvent::Kind::ApplySettings;
    e.settings = s;
    emit(e);
}

void Frontend::request_quick_slot(bool load) {
    FrontendEvent e;
    e.kind = load ? FrontendEvent::Kind::LoadGame : FrontendEvent::Kind::SaveGame;
    if (!load) e.name = "QUICKSAVE";
    emit(e);
}

std::vector<FrontendEvent> Frontend::take_events() {
    std::vector<FrontendEvent> out;
    out.swap(events_);
    return out;
}

const HeroTemplate* Frontend::hero_template(uint32_t hero_class) const {
    if (!data_.heroes) return nullptr;
    for (const HeroTemplate& h : *data_.heroes)
        if (h.summary.hero_class == hero_class) return &h;
    return nullptr;
}

void Frontend::build_credits() {
    // credits2.txt (OpenSacred menus.md "The credits", dort am Code 0x715F10 belegt): Wörter der Reihe nach,
    // "//" nimmt den Rest der Zeile, "TYPE = KEY" eine Überschrift, "SUB = KEY" einen Namen, "NEWLINE" eine
    // Leerzeile, alles andere wird übergangen.
    credits_.clear();
    const std::string& s = data_.credits;
    std::vector<std::string> words;
    size_t i = 0;
    while (i < s.size()) {
        if (s.compare(i, 2, "//") == 0) {
            while (i < s.size() && s[i] != '\n') ++i;
            continue;
        }
        if (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n') {
            ++i;
            continue;
        }
        // "=" ist ein eigenes Wort: die Datei schreibt "TYPE=KEY" ohne Leerzeichen (belegt an credits2.txt).
        if (s[i] == '=') {
            words.push_back("=");
            ++i;
            continue;
        }
        size_t j = i;
        while (j < s.size() && !(s[j] == ' ' || s[j] == '\t' || s[j] == '\r' || s[j] == '\n' || s[j] == '=') &&
               s.compare(j, 2, "//") != 0)
            ++j;
        words.push_back(s.substr(i, j - i));
        i = j;
    }
    for (size_t k = 0; k < words.size(); ++k) {
        const std::string& w = words[k];
        if ((w == "TYPE" || w == "SUB") && k + 2 < words.size() && words[k + 1] == "=") {
            CreditLine line;
            line.heading = w == "TYPE";
            line.text = data_.texts ? data_.texts->text_by_name(words[k + 2]) : words[k + 2];
            credits_.push_back(line);
            k += 2;
        } else if (w == "NEWLINE") {
            credits_.push_back(CreditLine());
        }
    }
}

void Frontend::draw_background(Ui& ui, int which) {
    Renderer* r = ui.renderer();
    if (!r || !assets_) return;
    const FrontendAssets::Picture& p = assets_->background(which);
    const UiScale& us = ui.scale();
    // Ränder breiter (oder hoher) Bildschirme: unscharfes, abgedunkeltes Abbild des Bildes über den ganzen
    // Schirm, dazu ein Schatten am 4:3-Rand (eigene Festlegung, docs/module-ui.md).
    const RectF full = backdrop_rect(us);
    if (p.backdrop) r->draw_sprite(p.backdrop, RectI{0, 0, 32, 24}, full, 0xff6a6a6au, BlendMode::Opaque);
    const RectF area = us.place(RectF{0, 0, 1024, 768});
    draw_area_shadow(r, *assets_, area, 64 * us.scale);
    r->fill_rect(area, 0xff000000u, BlendMode::Opaque);
}

void Frontend::frame(Renderer* r, int screen_w, int screen_h, const UiInput& in) {
    clock_ += in.dt;
    const UiScale us = ui_scale(screen_w, screen_h);
    if (r && last_scale_ != 0 && std::fabs(us.scale - last_scale_) > 1e-4f) fonts_.clear(r);
    last_scale_ = us.scale;
    // Unter der Abfrage bekommt der Bildschirm keine Eingabe.
    UiInput screen_in = in;
    if (quit_dialog_) {
        screen_in = UiInput();
        screen_in.dt = in.dt;
    }
    ui_->begin(r, us, screen_in);
    if (r) r->set_filter(TextureFilter::Linear);
    switch (screen_) {
        case Screen::Main:
        case Screen::Extras:
        case Screen::MpMenu:
            frame_menu(*ui_, screen_);
            break;
        case Screen::Multiplayer:
            frame_multiplayer(*ui_);
            break;
        case Screen::Hero:
            frame_hero(*ui_);
            break;
        case Screen::Loading:
            frame_loading(*ui_);
            break;
        case Screen::Options:
            frame_options(*ui_);
            break;
        case Screen::Credits:
            frame_credits(*ui_);
            break;
        case Screen::Saves:
            frame_saves(*ui_);
            break;
    }
    if (quit_dialog_) {
        UiInput dlg_in = in;
        if (quit_fresh_) dlg_in = UiInput();  // der öffnende Druck oder Esc zählt nicht für die Abfrage
        quit_fresh_ = false;
        dialog_ui_->begin(r, us, dlg_in);
        frame_quit_dialog(*dialog_ui_);
    }
}

void Frontend::request_music() {
    FrontendEvent m;
    m.kind = FrontendEvent::Kind::PlayMusic;
    m.name = look_ == Look::Underworld ? "MENU_ADDON" : "MUSIC_MENU";
    emit(m);
}

void Frontend::activate(Screen s, size_t index) {
    if (s == Screen::Main) {
        switch (index) {
            case 0:
                open_hero(look_ == Look::Underworld, true);
                break;  // Ancaria-Feldzug
            case 1:
                open_hero_list();
                break;  // Unterwelt-Feldzug: gespeicherte Helden
            case 2:
                open(Screen::MpMenu);
                break;
            case 3:
                open(Screen::Options);
                break;
            case 4:
                open_saves(false);
                break;  // Load Game: Fenster der Spielstände, nur Laden
            case 5:
                open(Screen::Extras);
                break;
            case 6: {
                // Beenden fragt nicht (menus.md: "the game closes at once, asking nothing").
                FrontendEvent e;
                e.kind = FrontendEvent::Kind::Quit;
                emit(e);
                break;
            }
            default:
                break;
        }
    } else if (s == Screen::MpMenu) {
        // Das Original öffnet hier sein Netz-Fenster je Art (LAN, geschlossenes, offenes Internet); die Engine hat
        // eine eigene Spielsuche (Paket net), die alle drei Zeilen öffnen (docs/abweichungen.md).
        if (index <= 2)
            open(Screen::Multiplayer);
        else
            open(Screen::Main);
    } else if (s == Screen::Extras) {
        if (index == 0)
            open(Screen::Credits);
        else if (index == 1 || index == 2) {
            FrontendEvent e;
            e.kind = FrontendEvent::Kind::PlayMovie;
            e.id = index == 1 ? 1 : 12;  // MovieCue::Intro, MovieCue::UnderworldIntro
            emit(e);
        } else if (index == 3)
            open(Screen::Main);
    }
}

void Frontend::frame_menu(Ui& ui, Screen s) {
    const bool uw = look_ == Look::Underworld;
    const int drops = water_main_.update(ui.input().dt);
    for (int k = 0; k < drops; ++k) {
        // Tropfen: SOUND_FX_WATERDRIPPLE01 oder 02 (7015, 7016) im Hauptmenü, Panorama nach der Spalte
        // (menus.md "The sound"; dort 0,1 bis 0,9 zufällig um die Spalte, hier nach der Spalte allein).
        rng_ = rng_ * 1103515245u + 12345u;
        FrontendEvent e;
        e.kind = FrontendEvent::Kind::PlaySound;
        e.id = (rng_ >> 16) & 1 ? 7016 : 7015;
        e.pan = (float(water_main_.last_drop_column()) - 32.0f) / 32.0f;
        emit(e);
    }
    if (ui.renderer() && assets_) {
        draw_background(ui, uw ? kBgMainUw : kBgMainSacred);
        if (!uw) {
            const TextureId sky = assets_->texture("UI_MAIN_SKY.TGA");
            ui.image(sky, RectI{0, 0, 1024, 256}, RectF{0, 0, 1024, 256}, 0xffffffffu, Anchor::Center,
                     BlendMode::Opaque);
        }
        water_main_.draw(ui, assets_->texture(uw ? "UI_UW_MAIN_CENTER.TGA" : "UI_MAIN_CENTER.TGA"),
                         assets_->texture(uw ? "UI_UW_MAIN_REF.TGA" : "UI_MAIN_REF.TGA"));
        const FrontendAssets::Picture& p = assets_->background(uw ? kBgMainUw : kBgMainSacred);
        ui.image(p.tex, RectI{0, 0, 1024, 768}, RectF{0, 0, 1024, 768});
    }
    const std::vector<MenuEntry>& entries = menu_entries(s);
    const UiInput& in = ui.input();
    // Tastatur: Pfeile wählen (gesperrte Einträge übersprungen), Eingabe löst aus, Esc zurück.
    const int n = int(entries.size());
    auto step_sel = [&](int dir) {
        int k = selected_;
        for (int tries = 0; tries < n; ++tries) {
            k = k < 0 ? (dir > 0 ? 0 : n - 1) : (k + dir + n) % n;
            if (entries[size_t(k)].enabled) {
                selected_ = k;
                return;
            }
        }
    };
    if (in.key_down) step_sel(1);
    if (in.key_up) step_sel(-1);
    if (in.key_down || in.key_up) kb_sel_ = true;
    const float alpha = float((std::min)(1.0, (clock_ - screen_since_) / 0.3));
    int clicked = -1;
    int hovered = -1;
    for (int k = 0; k < n; ++k) {
        const MenuEntry& e = entries[size_t(k)];
        const WidgetResult res = button_behavior(ui, kIdMenuBase + k, menu_entry_rect(e), e.enabled);
        if (res.state == WidgetState::Hover || res.state == WidgetState::Pressed) selected_ = hovered = k;
        if (res.clicked) clicked = k;
    }
    // Einträge wie cUI_StaticText64FX::Draw (0x754900, ui/menu_fx.h): Farbe aus Effekt-Texturen in
    // Bildschirmkoordinaten, Halo unter der Maus mit Nachleuchten. Ohne die Texturen der alte Verlauf.
    ensure_fx(ui);
    if (fx_glow_.size() != size_t(n)) fx_glow_.assign(size_t(n), 0.0f);
    for (int k = 0; k < n; ++k) {
        const MenuEntry& e = entries[size_t(k)];
        float& g = fx_glow_[size_t(k)];
        // 0x754B94: g = 1, solange die Maus im Rechteck ist, sonst sinkt g um 2 je Sekunde. Die Tastaturwahl (eigene
        // Ergänzung, das Original wählt nur mit der Maus) leuchtet nur, solange keine Maus über einem Eintrag liegt.
        if (hovered >= 0) kb_sel_ = false;
        const bool lit = hovered >= 0 ? hovered == k : (kb_sel_ && selected_ == k);
        g = (lit && e.enabled) ? 1.0f : (std::max)(0.0f, g - 2.0f * float(ui.input().dt));
        const std::string label = text(e.key);
        if (fx_.ready()) {
            const float cap = ui.cap_height(style_menu_item());
            const float baseline = std::floor(e.center_y + cap / 2 + 0.5f) - 2.0f;  // wie draw_menu_item
            fx_.draw(ui, int(s) * 16 + k, label, style_menu_item(), 512, baseline, clock_, g, alpha);
            continue;
        }
        MenuItemLook look;
        look.alpha = alpha;
        look.lit = selected_ == k;
        look.enabled = e.enabled;
        draw_menu_item(ui, label, 512, e.center_y, look, assets_ ? assets_->glow() : 0);
    }
    // Fassung unten rechts klein (das Original schreibt dort "2.28 ASE"; hier der Name der Engine).
    TextStyle ver = style_font7();
    ver.color = 0xc0e0d8c0u;
    ui.text("re-sacredgold", ver, 1012, 760, TextAlign::Right);
    if (in.key_enter && selected_ >= 0 && entries[size_t(selected_)].enabled) clicked = selected_;
    if (clicked >= 0) {
        activate(s, size_t(clicked));
        return;
    }
    if (in.key_escape) {
        if (s == Screen::Main) {
            // Esc im Hauptmenü fragt eine von acht Fragen UI_BUSY_REALLY_QUIT1..8 (menus.md, 0x712410).
            quit_dialog_ = true;
            quit_fresh_ = true;
            rng_ = rng_ * 1103515245u + 12345u;
            quit_question_ = 1 + int((rng_ >> 16) % 8);
        } else {
            open(Screen::Main);
        }
    }
}

void Frontend::ensure_fx(Ui& ui) {
    if (!fx_loaded_ && assets_ && ui.renderer()) {
        fx_loaded_ = true;
        fx_.set_images(assets_->texture_image("fx_multiTexBase06.tga"), assets_->texture_image("fx_multiTexGlow01.tga"),
                       assets_->texture_image("fx_multiTexGlow02.tga"));
    }
}

void Frontend::frame_quit_dialog(Ui& ui) {
    // Abfrage (cUI_BusyDlg, menus.md "The menu over a game", "The busy dialog"): Schirm abgedunkelt, Kasten
    // (288, 288)-(736, 480), Rahmen um (320, 320)-(704, 448), Frage weiß in der Mitte, Knöpfe bei quit_ok_rect().
    // Beide Flächen 0xAF000000 (0x722585, 0x7229E0); im Bild bleiben außen 0,28 bis 0,31 der Helligkeit.
    ui.fill(RectF{-2000, -2000, 5024, 4768}, 0xaf000000u);
    ui.fill(RectF{288, 288, 448, 192}, 0xaf000000u);
    draw_frame(ui, RectF{320, 320, 384, 128});
    char key[32];
    std::snprintf(key, sizeof(key), "UI_BUSY_REALLY_QUIT%d", quit_question_);
    TextStyle st = style_font1();
    const std::string q = text(busy_key_.empty() ? std::string(key) : busy_key_);
    if (ui.renderer()) {
        TextPainter& tp = ui.painter();
        const float sc = ui.scale().scale;
        std::vector<TextLine> lines = tp.wrap(q, st, sc, 360 * sc);
        const float step = 25 * sc;
        const RectF origin = ui.screen(RectF{512, 384, 0, 0});
        // Eine Zeile steht mit der Grundlinie auf 373 (Bilder saves-run/s07 und s13).
        float y = origin.y - step * float(lines.size()) / 2 + (373 - 384) * sc + step / 2;
        for (const TextLine& l : lines) {
            std::string s;
            for (size_t i = 0; i < l.words.size(); ++i) s += (i ? " " : "") + l.words[i].text;
            tp.draw(ui.renderer(), s, st, sc, origin.x, std::floor(y + 0.5f), TextAlign::Center);
            y += step;
        }
    }
    const WidgetResult ok = button(ui, kIdQuitOk, quit_ok_rect(), text("1024"));
    const WidgetResult cancel = button(ui, kIdQuitCancel, quit_cancel_rect(), text("1025"));
    if (ok.clicked || ui.input().key_enter) {
        quit_dialog_ = false;
        FrontendEvent e;
        e.id = uint32_t(busy_slot_);
        e.name = busy_name_;
        switch (busy_action_) {
            case BusyAction::Quit:
                e.kind = FrontendEvent::Kind::Quit;
                break;
            case BusyAction::ToMainMenu:
                e.kind = FrontendEvent::Kind::ToMainMenu;
                break;
            case BusyAction::SaveOverwrite:
                e.kind = FrontendEvent::Kind::SaveGame;
                break;
            case BusyAction::LoadSure:
                e.kind = FrontendEvent::Kind::LoadGame;
                break;
            case BusyAction::EraseSave:
                e.kind = FrontendEvent::Kind::DeleteSave;
                break;
        }
        emit(e);
        if (busy_action_ == BusyAction::SaveOverwrite) open(Screen::Main);  // wie bei der leeren Zeile
        if (busy_action_ == BusyAction::EraseSave) {
            FrontendEvent r;
            r.kind = FrontendEvent::Kind::RefreshSaves;
            emit(r);
        }
        busy_key_.clear();
        busy_action_ = BusyAction::Quit;
    } else if (cancel.clicked || ui.input().key_escape) {
        quit_dialog_ = false;
        busy_key_.clear();
        busy_action_ = BusyAction::Quit;
    }
}

void Frontend::open_busy(BusyAction a, const std::string& key, int slot) {
    busy_action_ = a;
    busy_key_ = key;
    busy_slot_ = slot;
    quit_dialog_ = true;
    quit_fresh_ = true;
}

void Frontend::draw_hero_info(Ui& ui, int figure) {
    // Eigene Ergänzung (das Original zeigt hier nichts): Klassenname und Grundwerte der Heldenvorlage
    // (Templates/Hero0*.ptx, Abschnitt 0xC7 @1055) oben mittig; Namen der Werte sind die Texte 1090 bis 1095
    // (OpenSacred character.md: UI_ATTRIB_*).
    const FigureDef& d = figures()[size_t(figure)];
    if (assets_) ui.image(assets_->glow(), RectI{0, 0, 64, 32}, RectF{172, 6, 680, 84}, 0xc0000000u);
    TextStyle name = style_menu_item();
    name.size = float(original_font_pixels(6));
    ui.text(text(std::to_string(d.hero_class)), name, 512, 42, TextAlign::Center);
    const HeroTemplate* h = hero_template(d.hero_class);
    if (!h) return;
    std::string line;
    for (int k = 0; k < 6; ++k) {
        if (k) line += "   ";
        line += text(std::to_string(1090 + k)) + " " + std::to_string(h->stats.base_attributes[k]);
    }
    TextStyle st = style_font1();
    st.color = 0xffe8e0c8u;
    ui.text(line, st, 512, 70, TextAlign::Center);
}

void Frontend::choice_drips(Ui& ui) {
    const UiInput& in = ui.input();
    const int drops = water_choice_.update(in.dt);
    for (int k = 0; k < drops; ++k) {
        // SOUND_FX_WATERDRIPPLE_CAVE01 oder 02 (7017, 7018) in der Heldenwahl (menus.md "The sound").
        rng_ = rng_ * 1103515245u + 12345u;
        FrontendEvent e;
        e.kind = FrontendEvent::Kind::PlaySound;
        e.id = (rng_ >> 16) & 1 ? 7018 : 7017;
        e.pan = (float(water_choice_.last_drop_column()) - 32.0f) / 32.0f;
        emit(e);
    }
}

void Frontend::draw_choice_background(Ui& ui) {
    const int bg = hero_uw_ ? kBgCharUw : kBgCharSacred;
    draw_background(ui, bg);
    // Wasser der Heldenwahl: Grund ui_char_center, Spiegel ui_char_ref beim Ancaria-Feldzug, keiner beim
    // Unterwelt-Feldzug (menus.md "The water").
    water_choice_.draw(ui, assets_->texture("UI_CHAR_CENTER.TGA"), hero_ref_ ? assets_->texture("UI_CHAR_REF.TGA") : 0);
    ui.image(assets_->background(bg).tex, RectI{0, 0, 1024, 768}, RectF{0, 0, 1024, 768});
}

void Frontend::draw_choice_panel(Ui& ui) {
    // Tafel (menus.md "The choice of the hero", dort am Code belegt): Füllung schwarz Alpha 159 über
    // (300, 563)-(723, 730), Rahmen um (320, 583)-(703, 710), Trennleiste auf Zeile 683 ab Spalte 300.
    ui.fill(RectF{300, 563, 424, 168}, 0x9f000000u);
    draw_frame(ui, RectF{320, 583, 384, 128});
    draw_separator(ui, 300, 683, 424);
}

void Frontend::frame_hero(Ui& ui) {
    if (hero_list_) {
        frame_hero_list(ui);
        return;
    }
    const std::vector<FigureDef>& figs = figures();
    const UiInput& in = ui.input();
    choice_drips(ui);
    // Figur unter der Maus (Fenster der Tabelle).
    int hovered = -1;
    for (size_t k = 0; k < figs.size(); ++k)
        if (ui.hover(figs[k].window) && !ui.blocked()) hovered = int(k);
    if (hovered != hovered_figure_) {
        hovered_figure_ = hovered;
        hover_since_ = clock_;
        if (voice_playing_) {
            FrontendEvent e;
            e.kind = FrontendEvent::Kind::StopVoice;
            emit(e);
            voice_playing_ = false;
        }
    }
    // Verweilt die Maus eine halbe Sekunde auf einer Figur, stellt die Klasse sich vor (menus.md "The sound").
    if (hovered >= 0 && !voice_playing_ && clock_ - hover_since_ >= 0.5) {
        FrontendEvent e;
        e.kind = FrontendEvent::Kind::PlaySound;
        e.id = class_intro_sound(figs[size_t(hovered)].hero_class);
        e.name = "voice";
        emit(e);
        voice_playing_ = true;
    }
    if (hovered >= 0 && in.mouse_pressed && !ui.blocked() && !ui.click_used()) {
        ui.use_click();
        if (chosen_ != hovered) {
            chosen_ = hovered;
            difficulty_ = 0;
            hero_name_for_ = -1;
        }
    }

    // Zeichnen: Wasser, Bild, Figuren.
    Renderer* r = ui.renderer();
    if (r && assets_) {
        draw_choice_background(ui);
        std::vector<bool> lit(figs.size(), false);
        for (size_t k = 0; k < figs.size(); ++k) lit[k] = int(k) == hovered || int(k) == chosen_;
        TextureId figures_tex = 0;
        int tw = 0, th = 0;
        const int target_h = (std::min)(1080, int(std::lround(768.0f * ui.scale().scale)));
        // Nur die Figur unter der Maus und die gewählte stehen im zweiten Licht (hero_figures.cpp).
        assets_->render_figures(hero_uw_, clock_, lit, target_h, &figures_tex, &tw, &th);
        if (figures_tex) ui.image(figures_tex, RectI{0, 0, tw, th}, RectF{0, 0, 1024, 768});
    }
    const int info = hovered >= 0 ? hovered : chosen_;
    if (info >= 0 && !original_mode_) draw_hero_info(ui, info);  // eigene Ergänzung, im Original-Modus aus

    draw_choice_panel(ui);
    const bool describe = hovered >= 0 && hovered != chosen_;
    std::vector<std::string> diffs = {text("UI_DIFFICULTY_BRONZE"), text("UI_DIFFICULTY_SILVER")};
    const RectF diff_bar{448, 606, 128, 37};
    if (describe) {
        // Beschreibung res:1060..1067 im Kasten 390 x 150 ab (316, 562), erste Grundlinie 580, Zeilen 20,
        // Farbe (198, 202, 187), Blocksatz.
        if (ui.renderer()) {
            TextStyle st = style_font1();
            st.color = 0xffc6cabbu;
            const float sc = ui.scale().scale;
            const std::string desc = text(std::to_string(class_description_number(figs[size_t(hovered)].hero_class)));
            TextPainter& tp = ui.painter();
            const std::vector<TextLine> lines = tp.wrap(desc, st, sc, 390 * sc);
            const RectF o = ui.screen(RectF{316, 580, 0, 0});
            tp.draw_lines(ui.renderer(), lines, st, sc, o.x, std::floor(o.y + 0.5f), 20 * sc, 390 * sc, true);
        }
    } else {
        button(ui, kIdHeroImport, hero_import_rect(), text("UI_IMPORT"), false);
        if (chosen_ >= 0 && mp_pending_.mode != MultiplayerChoice::Mode::None) {
            // Mehrspieler: Name aus der Spielsuche, Schwierigkeit legt der Host fest (Sitzung erstellen).
            const bool caret = std::fmod(clock_, 0.6) < 0.3;
            const std::string nm = !mp_pending_.player_name.empty()
                                       ? mp_pending_.player_name
                                       : text(class_default_name_key(figs[size_t(chosen_)].hero_class));
            draw_field(ui, RectF{380, 575, 264, 24}, nm, caret);
            TextStyle st = style_font1();
            st.color = 0xffe8e0c8u;
            ui.text(mp_pending_.mode == MultiplayerChoice::Mode::Host
                        ? "Mehrspieler: Sitzung " + mp_pending_.session_name
                        : "Mehrspieler: beitreten",
                    st, 512, 634, TextAlign::Center);
        } else if (chosen_ >= 0) {
            // Namensfeld (380..643, 575..598) mit dem Vorgabenamen der Klasse, Einfügemarke 0,3 s an, 0,3 s aus.
            const bool caret = std::fmod(clock_, 0.6) < 0.3 && ui.popup() == 0;
            if (hero_name_for_ != chosen_) {
                hero_name_ = text(class_default_name_key(figs[size_t(chosen_)].hero_class));
                hero_name_for_ = chosen_;
            }
            if (ui.popup() == 0) edit_hero_name(in);
            draw_field(ui, RectF{380, 575, 264, 24}, hero_name_, caret);
            combo(ui, kIdHeroDifficulty, diff_bar, diffs, difficulty_);
        }
    }
    const WidgetResult back = button(ui, kIdHeroBack, hero_back_rect(), text("UI_NET_BACK"));
    const WidgetResult start = button(ui, kIdHeroStart, hero_start_rect(), text("1029"), chosen_ >= 0);
    if (!describe && chosen_ >= 0 && mp_pending_.mode == MultiplayerChoice::Mode::None)
        combo_popup(ui, kIdHeroDifficulty, diff_bar, diffs, &difficulty_);
    if (start.clicked) {
        FrontendEvent e;
        e.kind = FrontendEvent::Kind::StartGame;
        e.hero_class = figs[size_t(chosen_)].hero_class;
        e.difficulty = difficulty_;
        e.underworld_campaign = !hero_ref_;  // Unterwelt-Feldzug ohne Spiegelbild (activate, Eintrag 1)
        e.name = hero_name_.empty() ? text(class_default_name_key(e.hero_class)) : hero_name_;
        if (mp_pending_.mode != MultiplayerChoice::Mode::None) {
            e.multiplayer = mp_pending_;
            if (e.multiplayer.player_name.empty()) e.multiplayer.player_name = e.name;
            e.name = e.multiplayer.player_name;
            if (mp_pending_.mode == MultiplayerChoice::Mode::Host) e.difficulty = create_difficulty_;
        }
        emit(e);
        progress_ = 0;
        open(Screen::Loading);
        return;
    }
    if (back.clicked || in.key_escape)
        open(mp_pending_.mode != MultiplayerChoice::Mode::None ? Screen::Multiplayer : Screen::Main);
}

void Frontend::frame_loading(Ui& ui) {
    Renderer* r = ui.renderer();
    if (r && assets_) {
        // Bild unabhängig vom Feldzug: GFXSTARTUP und GFXLOADING haben dieselbe Vorgabe PAK\LOADING0.BMP (0x81884B).
        const FrontendAssets::Picture& p = assets_->loading(false, loading_image_);
        const UiScale& us = ui.scale();
        const float cover = (std::max)(float(us.screen_w) / 1024.0f, float(us.screen_h) / 768.0f);
        const RectF full{(float(us.screen_w) - 1024 * cover) / 2, (float(us.screen_h) - 768 * cover) / 2, 1024 * cover,
                         768 * cover};
        if (p.backdrop) r->draw_sprite(p.backdrop, RectI{0, 0, 32, 24}, full, 0xff5a5a5au, BlendMode::Opaque);
        const RectF area = us.place(RectF{0, 0, 1024, 768});
        draw_area_shadow(r, *assets_, area, 64 * us.scale);
        if (p.tex)
            ui.image(p.tex, RectI{0, 0, p.w, p.h}, RectF{0, 0, 1024, 768}, 0xffffffffu, Anchor::Center,
                     BlendMode::Opaque);
    }
    // Balken und Schrittname wie dxDriver7_drawLoadingScreen (0x6468A0): Bilder 113 und 112 aus Sacred.exe, Text
    // per GDI (ui/loading_bar.h). Neu gezeichnet nur, wenn sich Füllung oder Text ändern, wie das Original.
    const float p = progress_ < 0 ? 0 : (progress_ > 1 ? 1 : progress_);
    if (r && assets_) {
        const int fill = loading_bar_fill(p * 100.0f);
        if (!bar_tex_ || fill != bar_fill_ || loading_step_ != bar_step_) {
            const Image img =
                compose_loading_bar(assets_->loading_bar(true), assets_->loading_bar(false), p * 100.0f, loading_step_);
            if (!bar_tex_ || !r->update_texture(bar_tex_, img)) bar_tex_ = r->create_texture(img);
            bar_fill_ = fill;
            bar_step_ = loading_step_;
        }
        if (bar_tex_)
            ui.image(bar_tex_, RectI{0, 0, kLoadingBarW, kLoadingBarH},
                     RectF{float(kLoadingBarX), float(kLoadingBarY), float(kLoadingBarW), float(kLoadingBarH)},
                     0xffffffffu, Anchor::Center, BlendMode::Opaque);
    }
    if (p >= 1 && (ui.input().key_escape || ui.input().mouse_released)) open(Screen::Main);
}

void Frontend::frame_options(Ui& ui) {
    // Das Original nimmt im Optionsfenster immer UW_option_1_01..12, unabhängig vom Feldzug (Exe 0x718CA0, Tabelle
    // 0x9E3DEC); die Ansicht des ersten Spiels hat dafür kein eigenes Bild gefunden.
    if (ui.renderer() && assets_) {
        draw_background(ui, kBgOptionsUw);
        ui.image(assets_->background(kBgOptionsUw).tex, RectI{0, 0, 1024, 768}, RectF{0, 0, 1024, 768});
    }
    if (opt_display_)
        frame_options_display(ui);
    else
        frame_options_boxes(ui);

    // Linker Knopf: UI_CANCEL (Exe 0x719A01, Knopf UI_BTN_CANCEL). Wirkung: verwerfen.
    const WidgetResult cancel = button(ui, kIdOptCancel, options_cancel_rect(), text("UI_CANCEL"), true, -3);
    const WidgetResult ok = button(ui, kIdOptOk, options_ok_rect(), text("UI_OK"), true, -3);
    if (!original_mode_) {
        const WidgetResult page =
            button(ui, kIdOptDisplay, options_display_rect(), opt_display_ ? "Optionen" : "Anzeige", true, -3);
        if (page.clicked) opt_display_ = !opt_display_;
    }
    // Klapplisten zuletzt (über allem).
    if (opt_display_) {
        std::vector<std::string> res_items;
        for (const auto& rr : option_resolutions())
            res_items.push_back(std::to_string(rr.first) + "x" + std::to_string(rr.second));
        const std::vector<std::string> mode_items = {"Fenster", "Randlos", "Exklusiv"};
        std::vector<std::string> scale_items;
        for (const UiScaleChoice& c : option_ui_scales()) scale_items.push_back(c.label);
        if (combo_popup(ui, kIdOptRes, options_resolution_bar(), res_items, &combo_res_)) {
            edit_.width = option_resolutions()[size_t(combo_res_)].first;
            edit_.height = option_resolutions()[size_t(combo_res_)].second;
        }
        if (combo_popup(ui, kIdOptMode, options_mode_bar(), mode_items, &combo_mode_))
            edit_.mode = WindowMode(combo_mode_);
        if (combo_popup(ui, kIdOptScale, options_scale_bar(), scale_items, &combo_scale_)) {
            edit_.ui_scale = option_ui_scales()[size_t(combo_scale_)].max_scale;
            edit_.ui_integer = option_ui_scales()[size_t(combo_scale_)].integer;
        }
    }
    if (ok.clicked) {
        settings_ = edit_;
        request_apply_settings(settings_);
        open(Screen::Main);
    } else if (cancel.clicked || ui.input().key_escape) {
        // Abbrechen schreibt nichts. Lautstärken und der Ton-Haken wirken schon beim Ziehen und bleiben im Speicher
        // (OS menus.md, Exe 0x717C20); beim nächsten Öffnen zeigt das Fenster sie wieder.
        settings_.music_volume = edit_.music_volume;
        settings_.opt.sfx_volume = edit_.opt.sfx_volume;
        settings_.opt.voice_volume = edit_.opt.voice_volume;
        settings_.opt.sound = edit_.opt.sound;
        edit_ = settings_;
        open(Screen::Main);
    }
}

// Sechs Kästen des Optionsfensters nach der Exe (docs/module-ui.md "Optionsfenster").
void Frontend::frame_options_boxes(Ui& ui) {
    struct Box {
        RectF box;   // Kasten (Rahmen)
        RectF fill;  // Füllung
        float title_x, title_y;
        const char* title;
    };
    static const Box boxes[6] = {
        {{64, 64, 384, 128}, {44, 44, 424, 168}, 152, 32, "UI_CFG_GFX_SETTINGS"},
        {{544, 64, 384, 128}, {524, 44, 424, 168}, 632, 32, "UI_CFG_SOUND_VOLUME"},
        {{64, 288, 384, 128}, {44, 268, 424, 168}, 152, 256, "UI_CFG_AUTOPICKUP"},
        {{544, 288, 384, 128}, {524, 268, 424, 168}, 632, 256, "UI_CFG_SOUND_QUALITY_TITLE"},
        {{64, 512, 384, 160}, {44, 492, 424, 200}, 152, 480, "UI_CFG_VARIOUS"},
        {{544, 512, 384, 64}, {524, 492, 424, 104}, 632, 480, "UI_CFG_WAN"},
    };
    for (const Box& b : boxes) ui.fill(b.fill, 0x9f000000u);
    for (const Box& b : boxes) {
        draw_frame(ui, b.box);
        draw_title_bar(ui, b.title_x, b.title_y, 200, text(b.title));
    }
    draw_separator(ui, 44, 310, 424);
    draw_separator(ui, 524, 310, 424);

    const TextStyle f3 = style_font3();
    // Beschriftung: Rechteck (x, y, w, 16), Schrift 3 weiß. Im Bild steht die Zeile ab y + 2 (Grundlinie y + 22,
    // Oberlänge 20), linksbündige Wörter ab x + 1, rechtsbündige enden an x + w (Orakel menus/m08).
    auto label = [&](const char* key, float x, float y, float w, bool right) {
        ui.text(text(key), f3, right ? x + w : x + 1, y + 22, right ? TextAlign::Right : TextAlign::Left);
    };
    int ctl = 0;
    auto id = [&] { return kIdOptCtl + ctl++; };
    GameOptions& o = edit_.opt;

    // Grafik: Detailstufe und Kartentransparenz.
    label("UI_CFG_GFX_DETAIL", 64, 116, 64, false);
    {
        const char* names[3] = {"UI_CFG_LOW", "UI_CFG_MEDIUM", "UI_CFG_HIGH"};
        const float ys[3] = {56, 93, 130};
        for (int i = 0; i < 3; ++i) {
            radio(ui, id(), 416, ys[i], i, &o.detail_level);
            label(names[i], 272, ys[i] + 4, 128, true);
        }
        label("UI_CFG_MAPTRANS", 66, 167, 192, false);
        float a = float(o.map_alpha) / 255.0f;
        if (slider(ui, id(), RectF{260, 167, 192, 32}, 255, &a))
            o.map_alpha = std::min(254, int(std::lround(a * 255.0f)));
    }
    // Lautstärke: Effekte, Sprache, Musik; wirken beim Ziehen.
    {
        const float ys[3] = {64, 112, 160};
        const char* names[3] = {"UI_CFG_SFX", "UI_CFG_SPEECH", "UI_CFG_SOUND"};
        for (int i = 0; i < 3; ++i) {
            label(names[i], 504, ys[i] + 4, 128, true);
            const float cur = i == 0   ? float(o.sfx_volume) / 126.0f
                              : i == 1 ? float(o.voice_volume) / 126.0f
                                       : float(edit_.music_volume) / 100.0f;
            float v = cur;
            if (slider(ui, id(), RectF{648, ys[i], 288, 32}, 126, &v)) {
                const int p = std::min(125, int(std::floor(v * 126.0f + 0.5f)));
                if (i == 0)
                    o.sfx_volume = p;
                else if (i == 1)
                    o.voice_volume = p;
                else {
                    edit_.music_volume = int(std::lround(v * 100.0f));
                    FrontendEvent e;
                    e.kind = FrontendEvent::Kind::MusicVolume;
                    e.value = float(edit_.music_volume) / 100.0f;
                    emit(e);
                }
            }
        }
    }
    // Einsammeln.
    {
        bool anim = o.pickup_anim != 0;
        label("UI_CFG_ANIM", 80, 278, 320, false);
        tick(ui, id(), 416, 276, &anim);
        o.pickup_anim = anim ? 1 : 0;
        label("UI_CFG_COLLECT", 80, 368, 320, false);
        const char* names[3] = {"UI_CFG_AUTO_ALL", "UI_CFG_AUTO_UNIQUE", "UI_CFG_AUTO_GOLD"};
        const float ys[3] = {330, 367, 404};
        for (int i = 0; i < 3; ++i) {
            radio(ui, id(), 416, ys[i], i, &o.pickup_auto);
            label(names[i], 272, ys[i] + 4, 128, true);
        }
    }
    // Tonqualität.
    {
        bool on = o.sound != 0;
        label("UI_CFG_SOUNDPLAYBACK", 560, 278, 320, false);
        tick(ui, id(), 896, 276, &on);
        o.sound = on ? 1 : 0;
        label("UI_CFG_SOUND_QUALITY", 560, 368, 320, false);
        const char* names[3] = {"UI_BTN_SNDQ_LOW", "UI_BTN_SNDQ_MID", "UI_BTN_SNDQ_HIGH"};
        const float ys[3] = {330, 367, 404};
        for (int i = 0; i < 3; ++i) {
            radio(ui, id(), 896, ys[i], i, &o.sound_quality);
            label(names[i], 752, ys[i] + 4, 128, true);
        }
    }
    // Sonstiges.
    {
        const char* names[5] = {"UI_CFG_AUTOFOLLOW", "UI_CFG_AUTOSAVE", "UI_CFG_EXPLORE", "UI_CFG_VIOLENCE",
                                "UI_CFG_FSAA_FILTER"};
        const float ys[5] = {507, 544, 581, 618, 655};
        int* fields[5] = {&o.auto_track, &o.autosave, &o.explore_map, &o.violence, &o.fsaa};
        for (int i = 0; i < 5; ++i) {
            if (fields[i] == &o.violence && !data_.violence_row) continue;
            bool on = *fields[i] != 0;
            label(names[i], 80, ys[i] + 4, 320, false);
            tick(ui, id(), 416, ys[i], &on);
            *fields[i] = on ? 1 : 0;
        }
    }
    // Internet: Datenfluss, 2 = DSL, 1 = ISDN.
    {
        label("UI_CFG_LANSPEED", 560, 535, 320, false);
        int sel = o.net_speed == 2 ? 0 : 1;
        radio(ui, id(), 896, 512, 0, &sel);
        label("UI_CFG_AB_DSL", 752, 516, 128, true);
        radio(ui, id(), 896, 549, 1, &sel);
        label("UI_CFG_AB_ISDN", 752, 553, 128, true);
        o.net_speed = sel == 0 ? 2 : 1;
    }
}

// Eigene Seite: Anzeige-Einstellungen der Engine (Meilenstein 14), im Original gibt es sie nicht.
void Frontend::frame_options_display(Ui& ui) {
    ui.fill(RectF{44, 44, 424, 232}, 0x9f000000u);
    draw_frame(ui, RectF{64, 64, 384, 192});
    draw_title_bar(ui, 152, 32, 200, "Anzeige");
    TextStyle label = style_font3();
    ui.text("Auflösung", label, 80, 90, TextAlign::Left);
    ui.text("Anzeige", label, 80, 130, TextAlign::Left);
    ui.text("VSync", label, 80, 170, TextAlign::Left);
    ui.text("Oberflächengröße", label, 80, 210, TextAlign::Left);
    ui.text("Intro-Filme überspringen", label, 80, 250, TextAlign::Left);

    std::vector<std::string> res_items;
    for (const auto& rr : option_resolutions())
        res_items.push_back(std::to_string(rr.first) + "x" + std::to_string(rr.second));
    const std::vector<std::string> mode_items = {"Fenster", "Randlos", "Exklusiv"};
    std::vector<std::string> scale_items;
    for (const UiScaleChoice& c : option_ui_scales()) scale_items.push_back(c.label);
    combo(ui, kIdOptRes, options_resolution_bar(), res_items, combo_res_);
    combo(ui, kIdOptMode, options_mode_bar(), mode_items, combo_mode_);
    tick(ui, kIdOptVsync, options_vsync_tick().x, options_vsync_tick().y, &edit_.vsync);
    tick(ui, kIdOptSkipIntro, options_skip_intro_tick().x, options_skip_intro_tick().y, &edit_.skip_intro);
    combo(ui, kIdOptScale, options_scale_bar(), scale_items, combo_scale_);
    TextStyle info = style_font7();
    info.color = 0xffd8d0b8u;
    ui.text(display_info_, info, 64, 700, TextAlign::Left);
}

void Frontend::frame_credits(Ui& ui) {
    const bool uw = look_ == Look::Underworld;
    water_main_.update(ui.input().dt);
    if (ui.renderer() && assets_) {
        draw_background(ui, uw ? kBgMainUw : kBgMainSacred);
        if (!uw)
            ui.image(assets_->texture("UI_MAIN_SKY.TGA"), RectI{0, 0, 1024, 256}, RectF{0, 0, 1024, 256}, 0xffffffffu,
                     Anchor::Center, BlendMode::Opaque);
        water_main_.draw(ui, assets_->texture(uw ? "UI_UW_MAIN_CENTER.TGA" : "UI_MAIN_CENTER.TGA"),
                         assets_->texture(uw ? "UI_UW_MAIN_REF.TGA" : "UI_MAIN_REF.TGA"));
        ui.image(assets_->background(uw ? kBgMainUw : kBgMainSacred).tex, RectI{0, 0, 1024, 768},
                 RectF{0, 0, 1024, 768});
    }
    // Zeilen in Schrift 3 mittig, Überschrift weiß, Name 0xFFFFFF80, 25 Pixel Abstand, Oberkante beginnt bei
    // 768 und steigt 50 Pixel je Sekunde (menus.md "The credits").
    const float top = 768.0f - 50.0f * float(clock_ - credits_start_);
    TextStyle st = style_font3();
    st.outline = 0xc0000000u;
    st.outline_width = 1.0f;
    for (size_t i = 0; i < credits_.size(); ++i) {
        const float y = top + 25.0f * float(i) + 19.0f;
        if (y < -30 || y > 800 || credits_[i].text.empty()) continue;
        st.color = credits_[i].heading ? 0xffffffffu : 0xffffff80u;
        ui.text(credits_[i].text, st, 512, y, TextAlign::Center);
    }
    const WidgetResult cancel = button(ui, kIdCreditsCancel, credits_cancel_rect(), text("UI_CANCEL"), true, -3);
    const bool done = top < -(25.0f * float(credits_.size()) + 100.0f);
    if (cancel.clicked || ui.input().key_escape || done) open(Screen::Extras);
}

}  // namespace sacred
