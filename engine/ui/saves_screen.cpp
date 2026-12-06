// Fenster der Spielstände (UI_WND_SAVEGAME) und Menü im Spiel (UI_WND_ESCMENU), Teil von Frontend (frontend.h).
//
// Herkunft: OpenSacred docs/re/menus.md "The saves' window" und "The menu over a game (Esc)", dort am Code der GOG-Exe
// belegt (0x71EFE0 Aufbau, 0x71C360 Wahl, 0x71CC90 Aktionen, 0x6BBBD0 Menü im Spiel); Lagen und Größen unverändert
// übernommen, also nicht an Bildern des Originals geprüft (kein Orakelbild dieser Fenster, wartet auf XP-Testrechner).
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

const RectF kGroupRect[4] = {{48, 48, 672, 128}, {48, 304, 672, 112}, {48, 439, 672, 112}, {48, 575, 672, 112}};
const float kPicX = 72;
const float kPicY[4] = {64, 312, 447, 583};

}  // namespace

void Frontend::open_saves(bool in_game) {
    saves_in_game_ = in_game;
    saves_sel_ = 1;
    saves_scroll_ = 0;
    save_edit_dirty_ = false;
    save_edit_.clear();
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
    save_edit_dirty_ = false;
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
    // Fenster (380, 284) 264 x 200, dunkel und durchscheinend, der Rahmen der Heldentafel um (400, 304) 224 x 160.
    ui.fill(RectF{380, 284, 264, 200}, 0xa0000000u);
    draw_frame(ui, RectF{400, 304, 224, 160});
    ensure_fx(ui);
    // Fünf Zeilen zu 32 Höhe bei 8, 44, 80, 116 und 152 im Fenster; Texte 1050, 1051, 1049, 1052, 1053.
    static const char* kKeys[5] = {"1050", "1051", "1049", "1052", "1053"};
    if (esc_glow_.size() != 5) esc_glow_.assign(5, 0.0f);
    int clicked = -1;
    for (int k = 0; k < 5; ++k) {
        const float top = 284.0f + 8.0f + 36.0f * float(k);
        const bool enabled = !(k == 2);  // Export (Fenster des Helden) ist noch nicht gebaut
        const WidgetResult res = button_behavior(ui, kIdEsc + k, RectF{380, top, 264, 32}, enabled);
        const bool lit = res.state == WidgetState::Hover || res.state == WidgetState::Pressed;
        float& g = esc_glow_[size_t(k)];
        g = lit ? 1.0f : (std::max)(0.0f, g - 2.0f * float(in.dt));
        if (res.clicked) clicked = k;
        const std::string label = text(kKeys[k]);
        const float cy = top + 16.0f;
        if (k == 1 && !save_enabled) {
            TextStyle st = style_menu_item();
            st.color = kRed;
            st.color_bottom = kRed;
            const float cap = ui.cap_height(st);
            ui.text(label, st, 512, std::floor(cy + cap / 2 + 0.5f) - 2.0f, TextAlign::Center);
        } else if (fx_.ready()) {
            const float cap = ui.cap_height(style_menu_item());
            fx_.draw(ui, 200 + k, label, style_menu_item(), 512, std::floor(cy + cap / 2 + 0.5f) - 2.0f, clock_, g, 1.0f);
        } else {
            MenuItemLook look;
            look.lit = lit;
            look.enabled = enabled;
            draw_menu_item(ui, label, 512, cy, look, assets_ ? assets_->glow() : 0);
        }
    }
    FrontendEvent e;
    if (!quit_dialog_) {
        // Nur senden, was gesetzt ist: die Vorgabe von FrontendEvent ist Quit.
        bool send = true;
        if (clicked == 0) e.kind = FrontendEvent::Kind::EscOptions;
        else if (clicked == 1 && save_enabled) e.kind = FrontendEvent::Kind::EscSave;
        else if (clicked == 3) open_busy(BusyAction::ToMainMenu, "UI_BUSY_2MAINMENU"), send = false;
        else if (clicked == 4 || in.key_escape) e.kind = FrontendEvent::Kind::EscContinue;
        else send = false;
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
    const bool uw = look_ == Look::Underworld;
    (void)uw;
    if (ui.renderer() && assets_) {
        draw_background(ui, kBgOptionsUw);
        ui.image(assets_->background(kBgOptionsUw).tex, RectI{0, 0, 1024, 768}, RectF{0, 0, 1024, 768});
    }
    const UiInput& in = ui.input();
    // Der Schnellspeicher (Platz 0) steht für sich, die Liste hat die übrigen.
    const SaveInfo* quick = nullptr;
    std::vector<const SaveInfo*> list;
    for (const SaveInfo& s : saves_) {
        if (s.slot == 0) quick = &s;
        else list.push_back(&s);
    }
    const int rows = int(list.size()) + (saves_in_game_ ? 1 : 0);  // im Spiel endet die Liste mit einer leeren Zeile
    const int max_scroll = (std::max)(0, rows - (saves_in_game_ ? 2 : 3));
    saves_scroll_ = (std::min)((std::max)(saves_scroll_, 0), max_scroll);
    auto row_save = [&](int g) -> const SaveInfo* {  // g = 1..3
        const int i = saves_scroll_ + g - 1;
        return i >= 0 && size_t(i) < list.size() ? list[size_t(i)] : nullptr;
    };
    auto row_exists = [&](int g) { return saves_scroll_ + g - 1 < rows; };

    // Flächen, Rahmen, Titel, Trennleisten.
    ui.fill(RectF{44, 44, 680, 136}, 0x9f000000u);
    ui.fill(RectF{44, 300, 680, 392}, 0x9f000000u);
    draw_frame(ui, RectF{64, 64, 640, 96});
    draw_frame(ui, RectF{64, 320, 640, 352});
    draw_separator(ui, 44, 419, 680);
    draw_separator(ui, 44, 555, 680);
    draw_title_bar(ui, 64, 32, 137, text("UI_SAVE_QUICKSAVE"));
    draw_title_bar(ui, 64, 288, 137, text("UI_SAVE_SAVEGAMES"));
    if (!quick) {
        ui.piece(1511, 48, 48);
        ui.piece(1512, 304, 48);
        ui.piece(1513, 560, 48);
    }

    // Wahl: ein Druck in die Gruppe wählt sie.
    for (int g = 0; g < 4; ++g) {
        if (g == 0 && !quick) continue;
        if (g > 0 && !row_exists(g)) continue;
        if (ui.hover(kGroupRect[g]) && in.mouse_pressed && !ui.blocked() && !ui.click_used()) {
            ui.use_click();
            if (saves_sel_ != g) save_edit_dirty_ = false;
            saves_sel_ = g;
        }
    }
    if (saves_sel_ > 0 && !row_exists(saves_sel_)) saves_sel_ = 1;
    const SaveInfo* sel = saves_sel_ == 0 ? quick : row_save(saves_sel_);

    // Name im Feld der gewählten Zeile im Spiel: Vorgabe der Zeile, getippt hängt sich an (OpenSacred: "the typing
    // goes after what it showed").
    const bool editing = saves_in_game_ && saves_sel_ > 0;
    std::string shown_edit;
    if (editing) {
        if (!save_edit_dirty_) save_edit_ = sel ? sel->name : text("UI_SAVE_EMPTY");
        if (!in.typed.empty() || in.key_backspace) {
            save_edit_dirty_ = true;
            auto cut = [](std::string& s) {
                if (s.empty()) return;
                size_t c = s.size() - 1;
                while (c > 0 && (static_cast<unsigned char>(s[c]) & 0xC0) == 0x80) --c;
                s.resize(c);
            };
            if (in.key_backspace) cut(save_edit_);
            for (size_t i = 0; i < in.typed.size();) {
                const unsigned char ch = static_cast<unsigned char>(in.typed[i]);
                const size_t len = ch < 0x80 ? 1 : (ch >= 0xF0 ? 4 : (ch >= 0xE0 ? 3 : 2));
                if (ch >= 0x20 && save_edit_.size() + len <= 40) save_edit_ += in.typed.substr(i, len);
                i += len;
            }
        }
        shown_edit = save_edit_;
        if (std::fmod(clock_, 0.6) < 0.3) shown_edit += "_";
    }

    // Gruppen: Bild, drei Felder (Name, Datei, Datum).
    TextStyle f1 = style_font1();
    for (int g = 0; g < 4; ++g) {
        const bool present = g == 0 ? true : row_exists(g);
        if (!present) continue;
        if (g == 0 && !quick) continue;
        const SaveInfo* s = g == 0 ? quick : row_save(g);
        const bool is_sel = saves_sel_ == g;
        const float py = kPicY[g];
        if (s && !s->picture.empty() && ui.renderer()) {
            TextureId& tex = save_pics_[s->slot];
            if (!tex) tex = ui.renderer()->create_texture(s->picture);
            if (tex) ui.image(tex, RectI{0, 0, s->picture.width, s->picture.height}, RectF{kPicX, py, 128, 96});
        } else {
            ui.fill(RectF{kPicX, py, 128, 96}, s ? 0xff303030u : 0x40808080u);  // leere Zeile: durchscheinendes Grau
        }
        for (int f = 0; f < 3; ++f) {
            const float fy = py + (f == 0 ? 0.0f : (f == 1 ? 34.0f : 68.0f));
            const bool name_field = f == 0 && g > 0 && saves_in_game_;
            ui.piece(name_field ? 331 : 332, 264, fy);
            ui.piece(333, 264, fy, 384, 26);
            ui.piece(334, 264 + 384 - 31, fy);
            std::string value;
            if (f == 0) value = s ? s->name : (g > 0 ? text("UI_SAVE_EMPTY") : "");
            else if (f == 1) value = s ? s->file : "";
            else value = s ? s->date : "";
            if (name_field && is_sel) value = shown_edit;
            TextStyle st = f1;
            st.color = is_sel ? kLit : 0xffffffffu;
            // Die Textausgabe liest "<" als Farbmarke; Namen wie "<empty>" erscheinen sonst leer.
            for (char& ch : value)
                if (ch == '<') ch = '(';
                else if (ch == '>') ch = ')';
            ui.text(value, st, 264 + 4, fy + 1 + 16, TextAlign::Left);
        }
        if (is_sel) {
            const RectF& r = kGroupRect[g];
            ui.piece(276, r.x, r.y, 32, 32);
            ui.piece(278, r.x + r.w - 32, r.y, 32, 32);
            ui.piece(277, r.x, r.y + r.h - 32, 32, 32);
            ui.piece(279, r.x + r.w - 32, r.y + r.h - 32, 32, 32);
        }
    }

    // Laufleiste: Pfeil hoch 287 bei (720, 336), Bahn 288, Pfeil runter 289 bei (720, 635), Griff 286.
    ui.piece(288, 720, 368, 28, 267);
    ui.piece(287, 720, 336);
    ui.piece(289, 720, 635);
    {
        const float span = float((std::max)(1, rows - 1));
        const float t = (std::min)(1.0f, float(saves_scroll_) / span);
        ui.piece(286, 720, 357 + t * (635 - 30 - 357));
    }
    const WidgetResult up = button_behavior(ui, kIdSvUp, RectF{720, 336, 28, 32}, true);
    const WidgetResult down = button_behavior(ui, kIdSvDown, RectF{720, 635, 28, 36}, true);
    // Nach dem Rollen steht ein anderer Spielstand in der gewählten Zeile: ein getippter Name gehört nicht zu ihm.
    if (up.clicked && saves_scroll_ > 0) --saves_scroll_, save_edit_dirty_ = false;
    if (down.clicked && saves_scroll_ < max_scroll) ++saves_scroll_, save_edit_dirty_ = false;

    // Knöpfe bei x 820, 92 x 32: Laden, Speichern, Löschen, Zurück.
    const bool can_load = sel != nullptr;
    const bool can_save = saves_in_game_ && saves_sel_ > 0;
    const WidgetResult load = button(ui, kIdSvLoad, RectF{820, 288, 92, 32}, text("UI_SAVE_LOAD"), can_load, -4);
    const WidgetResult save = button(ui, kIdSvSave, RectF{820, 352, 92, 32}, text("UI_SAVE_SAVE"), can_save, -4);
    const WidgetResult erase = button(ui, kIdSvDelete, RectF{820, 416, 92, 32}, text("UI_SAVE_ERASE"), can_load, -4);
    const WidgetResult back = button(ui, kIdSvBack, RectF{820, 672, 92, 32}, text("UI_NET_BACK"), true, -4);

    auto do_save = [&]() {
        const std::string name = save_edit_dirty_ ? save_edit_ : (sel ? sel->name : text("UI_SAVE_EMPTY"));
        busy_name_ = name;
        if (sel) {
            open_busy(BusyAction::SaveOverwrite, "UI_BUSY_SAVE_OVERWRITE", sel->slot);
        } else {
            FrontendEvent e;  // leere Zeile: sofort in den ersten freien Platz
            e.kind = FrontendEvent::Kind::SaveGame;
            e.id = uint32_t(-1);
            e.name = name;
            emit(e);
            open(Screen::Main);
        }
    };
    if (load.clicked && sel) open_busy(BusyAction::LoadSure, "UI_BUSY_LOAD_SURE", sel->slot);
    else if (save.clicked && can_save) do_save();
    else if (erase.clicked && sel) open_busy(BusyAction::EraseSave, "UI_BUSY_SAVE_ERASE", sel->slot);
    else if (in.key_enter && !quit_dialog_) {
        if (can_save && save_edit_dirty_) do_save();
        else if (sel) open_busy(BusyAction::LoadSure, "UI_BUSY_LOAD_SURE", sel->slot);
    }
    if (back.clicked || (in.key_escape && !quit_dialog_)) open(Screen::Main);
}

}  // namespace sacred
