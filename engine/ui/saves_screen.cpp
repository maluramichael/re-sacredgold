// Fenster der Spielstände (UI_WND_SAVEGAME) und Menü im Spiel (UI_WND_ESCMENU), Teil von Frontend (frontend.h).
//
// Herkunft: OpenSacred docs/re/menus.md "The saves' window" und "The menu over a game (Esc)", dort am Code der GOG-Exe
// belegt (0x71EFE0 Aufbau, 0x71C360 Wahl, 0x71CC90 Aktionen, 0x6BBBD0 Menü im Spiel); an Bildern des Originals 2.28
// nachgemessen (06.12.2026, Karte 3481, docs/module-ui.md "Spielstände und Menü im Spiel"). Namensfeld, graues
// Ersatzbild und Reihenfolge der Zeilen selbst an der Exe gelesen (0x71DE70, 0x71E1AA, 0x71DBE9).
#include <algorithm>
#include <cmath>

#include "gfx/renderer.h"
#include "ui/frontend.h"
#include "ui/frontend_assets.h"
#include "ui/widgets.h"

namespace sacred {
namespace {

enum SavesWidgetId : int {
    kIdSvLoad = 700,
    kIdSvSave,
    kIdSvDelete,
    kIdSvBack,
    kIdSvUp,
    kIdSvDown,
    kIdSvGroup = 710,  // + Gruppe 0..3
    kIdEsc = 720,      // + Zeile 0..4
};

constexpr uint32_t kLit = 0xffffff80u;
constexpr uint32_t kRed = 0xffff3333u;
// Menü im Spiel: flache Schrift ohne die Effekte des Hauptmenüs, am Bild gemessen (saves-run/s02-escmenu); unter der
// Maus fast weiß (OpenSacred menus.md, gesehen).
constexpr uint32_t kIvory = 0xffe6d7adu;  // (230, 215, 173)
constexpr uint32_t kIvoryLit = 0xfff9f9f9u;
// Leere Zeile und Spielstand ohne Bild: das Original füllt sein Bild mit 0x5555 in A4R4G4B4 (0x71DF61).
constexpr uint32_t kNoPicture = 0x55555555u;

const float kPicX = 72;
const float kPicY[4] = {64, 312, 447, 583};

// Rücktaste nimmt ein ganzes UTF-8-Zeichen; getippt wird bis 40 Byte, ohne Steuerzeichen.
void type_save_name(std::string& edit, const UiInput& in) {
    if (in.key_backspace && !edit.empty()) {
        size_t c = edit.size() - 1;
        while (c > 0 && (static_cast<unsigned char>(edit[c]) & 0xC0) == 0x80) --c;
        edit.resize(c);
    }
    for (size_t i = 0; i < in.typed.size();) {
        const unsigned char ch = static_cast<unsigned char>(in.typed[i]);
        const size_t len = ch < 0x80 ? 1 : (ch >= 0xF0 ? 4 : (ch >= 0xE0 ? 3 : 2));
        if (ch >= 0x20 && edit.size() + len <= 40) edit += in.typed.substr(i, len);
        i += len;
    }
}

}  // namespace

void Frontend::open_saves(bool in_game) {
    saves_in_game_ = in_game;
    saves_sel_ = 1;
    saves_scroll_ = 0;
    save_edit_refresh_ = false;
    FrontendEvent e;
    e.kind = FrontendEvent::Kind::RefreshSaves;
    emit(e);
    open(Screen::Saves);
}

void Frontend::set_saves(std::vector<SaveInfo> saves) {
    saves_ = std::move(saves);
    // Bilder neu hochladen.
    if (ui_ && ui_->renderer())
        for (auto& kv : save_pics_)
            if (kv.second) ui_->renderer()->destroy_texture(kv.second);
    save_pics_.clear();
}

void Frontend::new_game_session() {
    for (std::string& s : save_edit_) s.clear();
    save_edit_refresh_ = false;
}

void Frontend::frame_esc_menu(Renderer* r, int screen_w, int screen_h, const UiInput& in, bool save_enabled) {
    clock_ += in.dt;
    const UiScale us = ui_scale(screen_w, screen_h);
    UiInput screen_in = in;
    if (quit_dialog_) {
        screen_in = UiInput();
        screen_in.dt = in.dt;
    }
    ui_->begin(r, us, screen_in);
    if (r) r->set_filter(TextureFilter::Linear);
    Ui& ui = *ui_;
    // Fenster (380, 284) 264 x 200, dunkel und durchscheinend, der Rahmen der Heldentafel um (400, 304) 224 x 160. Die
    // Welt scheint darin mit 0,57 ihrer Helligkeit durch, außerhalb bleibt sie unverändert (gemessen, s01 gegen s02).
    ui.fill(RectF{380, 284, 264, 200}, 0x6e000000u);
    draw_frame(ui, RectF{400, 304, 224, 160});
    // Fünf Zeilen zu 32 Höhe bei 8, 44, 80, 116 und 152 im Fenster; Texte 1050, 1051, 1049, 1052, 1053.
    static const char* kKeys[5] = {"1050", "1051", "1049", "1052", "1053"};
    int clicked = -1;
    for (int k = 0; k < 5; ++k) {
        const float top = 284.0f + 8.0f + 36.0f * float(k);
        const bool enabled = !(k == 2);  // Export (Fenster des Helden) ist noch nicht gebaut
        const WidgetResult res = button_behavior(ui, kIdEsc + k, RectF{380, top, 264, 32}, enabled);
        const bool lit = res.state == WidgetState::Hover || res.state == WidgetState::Pressed;
        if (res.clicked) clicked = k;
        const std::string label = text(kKeys[k]);
        TextStyle st = style_menu_item();
        st.color = (k == 1 && !save_enabled) ? kRed : (lit && enabled ? kIvoryLit : kIvory);
        st.color_bottom = 0;
        st.outline = 0;
        const float baseline = std::floor(top + 16.0f + ui.cap_height(st) / 2 + 0.5f) - 2.0f;
        TextStyle shadow = st;  // dunkler Schatten zwei Pixel rechts unten (am Bild gesehen)
        shadow.color = 0xc0000000u;
        ui.text(label, shadow, 514, baseline + 2, TextAlign::Center);
        ui.text(label, st, 512, baseline, TextAlign::Center);
    }
    FrontendEvent e;
    if (!quit_dialog_) {
        // Nur senden, was gesetzt ist: die Vorgabe von FrontendEvent ist Quit.
        bool send = true;
        if (clicked == 0)
            e.kind = FrontendEvent::Kind::EscOptions;
        else if (clicked == 1 && save_enabled)
            e.kind = FrontendEvent::Kind::EscSave;
        else if (clicked == 3)
            open_busy(BusyAction::ToMainMenu, "UI_BUSY_2MAINMENU"), send = false;
        else if (clicked == 4 || in.key_escape)
            e.kind = FrontendEvent::Kind::EscContinue;
        else
            send = false;
        if (send) emit(e);
    }
    if (quit_dialog_) {
        UiInput dlg_in = in;
        if (quit_fresh_) dlg_in = UiInput();
        quit_fresh_ = false;
        dialog_ui_->begin(r, us, dlg_in);
        frame_quit_dialog(*dialog_ui_);
    }
}

void Frontend::frame_saves(Ui& ui) {
    if (ui.renderer() && assets_) {
        // Zwölf Kacheln UW_option_01..12 (Namen in der Exe ab 0x9E4784), nicht die der Optionen (UW_option_1_*).
        draw_background(ui, kBgSavesUw);
        ui.image(assets_->background(kBgSavesUw).tex, RectI{0, 0, 1024, 768}, RectF{0, 0, 1024, 768});
    }
    const UiInput& in = ui.input();
    // Der Schnellspeicher (Platz 0) steht für sich, die Liste hat die übrigen.
    const SaveInfo* quick = nullptr;
    std::vector<const SaveInfo*> list;
    for (const SaveInfo& s : saves_) {
        if (s.slot == 0 || s.quick)
            quick = &s;
        else
            list.push_back(&s);
    }
    // Immer drei Zeilen; im Spiel endet die Liste mit einer leeren, im Menü mit dem letzten Spielstand.
    const int max_scroll = (std::max)(0, int(list.size()) - (saves_in_game_ ? 2 : 3));
    saves_scroll_ = (std::min)((std::max)(saves_scroll_, 0), max_scroll);
    auto row_save = [&](int g) -> const SaveInfo* {  // g = 1..3
        const int i = saves_scroll_ + g - 1;
        return i >= 0 && size_t(i) < list.size() ? list[size_t(i)] : nullptr;
    };
    const std::string empty = text("UI_SAVE_EMPTY");
    auto row_name = [&](int g) {
        const SaveInfo* s = row_save(g);
        return s ? s->name : empty;
    };
    draw_saves_frames(ui, quick != nullptr);

    // Wahl: ein Druck in die Gruppe wählt sie und holt ihren Namen ins Feld (auch ein Druck in die gewählte).
    for (int g = 0; g < 4; ++g) {
        if (g == 0 && !quick) continue;
        if (ui.hover(saves_group_rect(g)) && in.mouse_pressed && !ui.blocked() && !ui.click_used()) {
            ui.use_click();
            saves_sel_ = g;
            save_edit_refresh_ = true;
        }
    }
    if (saves_sel_ == 0 && !quick) saves_sel_ = 1;
    const SaveInfo* sel = saves_sel_ == 0 ? quick : row_save(saves_sel_);

    // Namensfelder im Spiel (0x71E1AA): jede nicht gewählte Zeile zeigt ihren Namen bzw. <empty>. Das Feld der
    // gewählten behält seinen Inhalt, bis man hineindrückt oder rollt: beim ersten Öffnen einer Sitzung ist es leer,
    // beim nächsten steht noch das Getippte darin.
    const bool editing = saves_in_game_ && saves_sel_ > 0;
    if (saves_in_game_) {
        for (int g = 1; g <= 3; ++g)
            if (g != saves_sel_ || save_edit_refresh_) save_edit_[g] = row_name(g);
        if (editing) save_edit_refresh_ = false;
    }
    if (editing) type_save_name(save_edit_[saves_sel_], in);

    for (int g = 0; g < 4; ++g) {
        if (g == 0 && !quick) continue;
        draw_save_group(ui, g, g == 0 ? quick : row_save(g), empty);
    }

    frame_saves_scroll(ui, list.size(), max_scroll);
    frame_saves_buttons(ui, sel, row_name(saves_sel_), empty);
}

// Laufleiste: Pfeil hoch 287 bei (720, 336), Bahn 288, Pfeil runter 289 bei (720, 635), Griff 286.
void Frontend::frame_saves_scroll(Ui& ui, size_t rows, int max_scroll) {
    ui.piece(288, 720, 368, 28, 267);
    ui.piece(287, 720, 336);
    ui.piece(289, 720, 635);
    {
        // Die Bahn rechnet mit der Länge der Liste (im Spiel samt der leeren Zeile) minus 1.
        const float span = float((std::max)(1, int(rows) + (saves_in_game_ ? 1 : 0) - 1));
        const float t = (std::min)(1.0f, float(saves_scroll_) / span);
        ui.piece(286, 720, 357 + t * (635 - 30 - 357));
    }
    const WidgetResult up = button_behavior(ui, kIdSvUp, RectF{720, 336, 28, 32}, true);
    const WidgetResult down = button_behavior(ui, kIdSvDown, RectF{720, 635, 28, 36}, true);
    // Nach dem Rollen steht ein anderer Spielstand in der gewählten Zeile: sein Name kommt ins Feld (0x71E59A).
    if (up.clicked && saves_scroll_ > 0) --saves_scroll_, save_edit_refresh_ = true;
    if (down.clicked && saves_scroll_ < max_scroll) ++saves_scroll_, save_edit_refresh_ = true;
}

// sel: der gewählte Spielstand, row_name: der Name, den seine Zeile ohne Eingabe zeigt.
void Frontend::frame_saves_buttons(Ui& ui, const SaveInfo* sel, const std::string& row_name, const std::string& empty) {
    const UiInput& in = ui.input();
    // Knöpfe bei x 820, 92 x 32: Laden, Speichern, Löschen, Zurück.
    const bool can_load = sel != nullptr;
    const bool can_save = saves_in_game_ && saves_sel_ > 0;
    const WidgetResult load = button(ui, kIdSvLoad, saves_load_rect(), text("UI_SAVE_LOAD"), can_load, -4);
    const WidgetResult save = button(ui, kIdSvSave, saves_save_rect(), text("UI_SAVE_SAVE"), can_save, -4);
    const bool can_erase = sel && !sel->read_only;
    const WidgetResult erase = button(ui, kIdSvDelete, RectF{820, 416, 92, 32}, text("UI_SAVE_ERASE"), can_erase, -4);
    const WidgetResult back = button(ui, kIdSvBack, RectF{820, 672, 92, 32}, text("UI_NET_BACK"), true, -4);

    if (load.clicked && sel)
        open_busy(BusyAction::LoadSure, "UI_BUSY_LOAD_SURE", sel->slot);
    else if (save.clicked && can_save)
        save_in_row(sel, empty);
    else if (erase.clicked && can_erase)
        open_busy(BusyAction::EraseSave, "UI_BUSY_SAVE_ERASE", sel->slot);
    else if (in.key_enter && !quit_dialog_) {
        // Enter speichert eine Zeile mit geändertem Namen und lädt sonst (0x71CE0B).
        if (can_save && save_edit_[saves_sel_] != row_name)
            save_in_row(sel, empty);
        else if (sel)
            open_busy(BusyAction::LoadSure, "UI_BUSY_LOAD_SURE", sel->slot);
    }
    if (back.clicked || (in.key_escape && !quit_dialog_)) open(Screen::Main);
}

void Frontend::save_in_row(const SaveInfo* sel, const std::string& empty) {
    std::string name = save_edit_[saves_sel_];
    // Der Platzhalter gehört nicht zum Namen.
    if (!empty.empty() && name.compare(0, empty.size(), empty) == 0) name.erase(0, empty.size());
    busy_name_ = name;
    if (sel && !sel->read_only) {
        open_busy(BusyAction::SaveOverwrite, "UI_BUSY_SAVE_OVERWRITE", sel->slot);
        return;
    }
    FrontendEvent e;  // leere Zeile oder Stand des Originals: sofort in den ersten freien Platz
    e.kind = FrontendEvent::Kind::SaveGame;
    e.id = uint32_t(-1);
    e.name = name;
    emit(e);
    open(Screen::Main);
}

// Flächen, Rahmen, Titel, Trennleisten.
void Frontend::draw_saves_frames(Ui& ui, bool has_quick) const {
    ui.fill(RectF{44, 44, 680, 136}, 0x9f000000u);
    ui.fill(RectF{44, 300, 680, 392}, 0x9f000000u);
    draw_frame(ui, RectF{64, 64, 640, 96});
    draw_frame(ui, RectF{64, 320, 640, 352});
    draw_separator(ui, 44, 419, 680);
    draw_separator(ui, 44, 555, 680);
    draw_title_bar(ui, 64, 32, 137, text("UI_SAVE_QUICKSAVE"));
    draw_title_bar(ui, 64, 288, 137, text("UI_SAVE_SAVEGAMES"));
    if (!has_quick) {
        ui.piece(1511, 48, 48);
        ui.piece(1512, 304, 48);
        ui.piece(1513, 560, 48);
    }
}

// Eine Gruppe: Bild, drei Felder (Name, Datei, Datum); eine leere Zeile zeigt dreimal <empty>.
void Frontend::draw_save_group(Ui& ui, int g, const SaveInfo* s, const std::string& empty) {
    draw_save_picture(ui, kPicY[g], s);
    for (int f = 0; f < 3; ++f) draw_save_field(ui, g, f, save_field_text(g, f, s, empty));
    if (saves_sel_ == g) draw_save_corners(ui, g);
}

void Frontend::draw_save_picture(Ui& ui, float py, const SaveInfo* s) {
    if (!s || s->picture.empty() || !ui.renderer()) {
        ui.fill(RectF{kPicX, py, 128, 96}, kNoPicture);
        return;
    }
    TextureId& tex = save_pics_[s->slot];
    if (!tex) tex = ui.renderer()->create_texture(s->picture);
    if (tex) ui.image(tex, RectI{0, 0, s->picture.width, s->picture.height}, RectF{kPicX, py, 128, 96});
}

// Field f (0 name, 1 file, 2 date) of group g; in the game the name of a row is the one being typed.
std::string Frontend::save_field_text(int g, int f, const SaveInfo* s, const std::string& empty) const {
    if (f == 0) return g > 0 && saves_in_game_ ? save_edit_[g] : (s ? s->name : empty);
    if (f == 1) return s ? s->file : empty;
    return s ? s->date : empty;
}

void Frontend::draw_save_field(Ui& ui, int g, int f, std::string value) const {
    const bool is_sel = saves_sel_ == g;
    const float fy = kPicY[g] + (f == 0 ? 0.0f : (f == 1 ? 34.0f : 68.0f));
    const bool name_field = f == 0 && g > 0 && saves_in_game_;
    // 0x7382F0: linkes Ende links vor dem Feld, Mitte darüber gestreckt, rechtes Ende dahinter, so breit wie
    // die Mitte; sichtbar von x 236 bis 677 (Bild saves-run/s06).
    ui.piece(name_field ? 331 : 332, 264 - 31, fy, 31);
    ui.piece(333, 264, fy, 384, 26);
    ui.piece(334, 264 + 384, fy, 31);
    if (name_field && is_sel && std::fmod(clock_, 0.6) < 0.3) value += "_";
    TextStyle st = style_font1();
    st.literal = true;  // "<empty>" und getippte Namen: "<" ist hier keine Farbmarke
    st.color = is_sel ? kLit : 0xffffffffu;
    // Schrift ab (269, y + 19), an den Bildern saves-run/s06 gemessen (Textrechteck x + 4, y + 2, 0x73831C).
    ui.text(value, st, 264 + 5, fy + 19, TextAlign::Left);
}

// The corners of the chosen group.
void Frontend::draw_save_corners(Ui& ui, int g) {
    const RectF r = saves_group_rect(g);
    // Reihenfolge 278, 276, 279, 277 (menus.md, 0x71C360; im Orakel menus/m07 die Rücken außen).
    // Verkleinert ohne Filter, wie am Orakelbild gesehen.
    if (ui.renderer()) ui.renderer()->set_filter(TextureFilter::Point);
    ui.piece(278, r.x, r.y, 32, 32);
    ui.piece(276, r.x + r.w - 32, r.y, 32, 32);
    ui.piece(279, r.x, r.y + r.h - 32, 32, 32);
    ui.piece(277, r.x + r.w - 32, r.y + r.h - 32, 32, 32);
    if (ui.renderer()) ui.renderer()->set_filter(TextureFilter::Linear);
}

}  // namespace sacred
