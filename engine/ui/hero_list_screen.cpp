// Charakterliste (Frontend::frame_hero_list): der Unterwelt-Feldzug stellt keine Klassen auf die Sockel, sondern die
// Helden aus save/hero00..07.pax (gamedata/hero_save.h), freie Sockel heißen "<empty>". Dasselbe Bild nutzt das
// Original für die Charakterwahl im Netz (dort mit Titel und "New Character").
//
// Herkunft: Bilder des laufenden Originals 2.28 (06.12.2026) und OpenSacred docs/re/underworld.md "The heroes of
// save/hero*.pax" (dort am Code 0x70C4A0, 0x70C7E0, 0x6F15A0, 0x70CA30 gelesen).
//   - Sockel n trägt die Datei heroNN.pax, Lage und Drehung vom Eintrag n der Figurentabelle, Standbewegung der
//     Klasse, Ausrüstung aus der Übersicht 0xC3.
//   - Freier Sockel: "<empty>" mittig, 17 Pixel unter der Mitte des Fensters (an den Bildern gemessen).
//   - Schild eines Helden: so breit wie das Fenster, von zwei Zeilen über dessen Unterkante bis 5 darunter; Name,
//     "Level: n" und Medaille der höchsten gewonnenen Schwierigkeit in der Farbe der Klasse (Exe 0x43C250).
//   - Wählbar ab Stufe 25; darunter nur der rote Hinweis UI_ADDON_MINREQ, solange die Maus auf ihm steht.
//   - Gewählt: Name im Feld (nicht änderbar), rotes Kreuz (Bild 129), Schwierigkeit, "Start Game" an.
#include <algorithm>
#include <cmath>

#include "ui/frontend.h"

#include "gamedata/hero_save.h"
#include "gamedata/items.h"
#include "gamedata/weapons.h"
#include "gfx/renderer.h"
#include "ui/frontend_assets.h"
#include "ui/widgets.h"

namespace sacred {
namespace {

constexpr int kIdListBack = 220, kIdListStart = 221, kIdListDifficulty = 222;
constexpr uint32_t kMinLevel = 25;

// Farbe des Namensschilds je Klasse (Exe 0x43C250, Sprungtabelle 0x43C2AC, selbst gelesen).
uint32_t class_color(uint32_t hero_class) {
    switch (hero_class) {
        case 1:
            return 0xff87cefau;
        case 2:
            return 0xffe38217u;
        case 3:
            return 0xff6c4ce5u;
        case 4:
            return 0xffa020f0u;
        case 5:
            return 0xff228b22u;
        case 6:
        case 7:
            return 0xffb75555u;
        case 8:
            return 0xff00ffffu;
        case 9:
            return 0xffff6c00u;
    }
    return 0xff000000u;
}

// Klasse dessen, was die Figur in den Händen hält (0x546F80, OpenSacred motions.md): 8 für eine Waffe in jeder
// Hand außer einem Schild, sonst die Waffenart (Weapon.pak +0x1E) rechts, sonst links, 0 ohne; 14 zählt als 12.
int held_class(const WeaponTable& weapons, const ItemTable& items, uint32_t left, uint32_t right) {
    const WeaponRecord* l = left ? weapons.find(left) : nullptr;
    const WeaponRecord* r = right ? weapons.find(right) : nullptr;
    const int lk = l ? l->weapon_kind : 0, rk = r ? r->weapon_kind : 0;
    if (left && right && left < items.size() && items[left].category() != 13) return lk || rk ? 8 : 0;
    const int k = right ? rk : lk;
    return k == 14 ? 12 : k;
}

// Figur eines gespeicherten Helden: Sockel seines Platzes, Haltung nach dem, was er in den Händen hält.
FigureDef saved_figure(const std::vector<FigureDef>& table, const HeroSave& h, const WeaponTable* weapons,
                       const ItemTable* items) {
    FigureDef d = table[size_t(h.slot)];
    const uint32_t cls = h.summary.hero_class == 7 ? 6u : h.summary.hero_class;
    for (const FigureDef& t : table)
        if (t.hero_class == cls) d.motion_slot = d.motion_fallback = t.motion_slot;
    d.hero_class = cls;
    d.full_outfit = true;
    d.outfit = {};
    for (size_t i = 0; i < d.outfit.size() && i < h.summary.equipment.size(); ++i) d.outfit[i] = h.summary.equipment[i];
    // Tabelle 0x956E40: Stehen 1 + Klasse, Kampfhaltung 14 + Klasse (Klassen 0 bis 12), die Klasse 13 hat eigene
    // Plätze 235 und 236. Vampirin und Dunkelelfe stehen in der Kampfhaltung (0x6F4C58).
    if (weapons && items) {
        const int k = held_class(*weapons, *items, d.outfit[12], d.outfit[13]);
        const bool stance = cls == 4 || cls == 6;
        d.motion_slot = k == 13 ? (stance ? 236 : 235) : (stance ? 14 : 1) + k;
    }
    return d;
}

}  // namespace

const HeroSave* Frontend::saved_hero(int slot) const {
    if (data_.hero_saves)
        for (const HeroSave& h : *data_.hero_saves)
            if (h.slot == slot) return &h;
    return nullptr;
}

void Frontend::open_hero_list() {
    open_hero(true, false);
    hero_list_ = true;
}

void Frontend::draw_saved_label(Ui& ui, int slot) {
    const RectF w = figures_gold_[size_t(slot)].window;
    const HeroSave* h = saved_hero(slot);
    const float cx = w.x + w.w / 2;
    if (!h) {
        TextStyle st = style_font3();
        st.literal = true;
        st.color = slot == hovered_figure_ ? 0xffffff80u : 0xffffffffu;
        ui.text(text("UI_SAVE_EMPTY"), st, cx, std::floor(w.y + w.h / 2) + 23, TextAlign::Center);
        return;
    }
    const RectF box{w.x, w.y + w.h - 38, w.w, 43};
    ui.fill(box, slot == chosen_ ? 0x7f000068u : 0x9f000000u);
    TextStyle st;
    st.face = FontFace::Carolingia;
    st.size = float(original_font_pixels(2));
    st.color = class_color(h->summary.hero_class);
    st.literal = true;
    ui.text(h->summary.name, st, cx, box.y + 15, TextAlign::Center);
    // "Level: 29 " und die Medaille der höchsten gewonnenen Schwierigkeit (Bilder 414 bis 418 in
    // GUI_main_icons.TGA, ab (137, 18) alle 17 Spalten, 16 x 16), zusammen mittig.
    int medal = 0;
    for (int d = 0; d < 6; ++d)
        if (h->summary.wins[d]) medal = d;
    const std::string level = text("1070") + ": " + std::to_string(h->summary.level) + " ";
    const bool has_medal = medal < 5;
    const float tw = ui.renderer() ? ui.text_width(level, st) : 0;
    const float x = std::floor(cx - (tw + (has_medal ? 16.0f : 0.0f)) / 2);
    ui.text(level, st, x, box.y + 34, TextAlign::Left);
    if (has_medal && assets_)
        ui.image(assets_->texture("GUI_MAIN_ICONS.TGA"), RectI{137 + 17 * medal, 18, 16, 16},
                 RectF{x + tw, box.y + 23, 16, 16});
}

void Frontend::frame_hero_list(Ui& ui) {
    const std::vector<FigureDef>& pedestals = figures_gold_;
    const UiInput& in = ui.input();
    choice_drips(ui);

    int hovered = -1;
    for (size_t k = 0; k < pedestals.size(); ++k)
        if (ui.hover(pedestals[k].window) && !ui.blocked()) hovered = int(k);
    hovered_figure_ = hovered;
    const HeroSave* under = saved_hero(hovered);
    if (under && under->summary.level >= kMinLevel && in.mouse_pressed && !ui.blocked() && !ui.click_used()) {
        ui.use_click();
        if (chosen_ != hovered) {
            chosen_ = hovered;
            difficulty_ = 0;
        }
    }

    Renderer* r = ui.renderer();
    if (r && assets_) {
        draw_choice_background(ui);
        std::vector<FigureDef> defs;
        std::vector<bool> lit;
        if (data_.hero_saves)
            for (const HeroSave& h : *data_.hero_saves) {
                defs.push_back(saved_figure(pedestals, h, data_.weapons, data_.items));
                lit.push_back(h.slot == hovered || h.slot == chosen_);
            }
        TextureId tex = 0;
        int tw = 0, th = 0;
        const int target_h = (std::min)(1080, int(std::lround(768.0f * ui.scale().scale)));
        if (!defs.empty()) assets_->render_saved_figures(defs, clock_, lit, target_h, &tex, &tw, &th);
        if (tex) ui.image(tex, RectI{0, 0, tw, th}, RectF{0, 0, 1024, 768});
    }
    for (int slot = 0; slot < int(pedestals.size()); ++slot) draw_saved_label(ui, slot);
    if (under && under->summary.level < kMinLevel) {
        TextStyle st = style_font3();
        st.color = 0xffff0000u;
        ui.text(text("UI_ADDON_MINREQ"), st, 512, 107, TextAlign::Center);  // ab Zeile 92 (OpenSacred)
    }

    draw_choice_panel(ui);
    const HeroSave* h = saved_hero(chosen_);
    draw_field(ui, RectF{380, 575, 264, 24}, h ? h->summary.name : std::string(), false, false);
    std::vector<std::string> diffs;
    const RectF diff_bar{448, 606, 128, 37};
    if (h) {
        static const char* const kKeys[5] = {"UI_DIFFICULTY_BRONZE", "UI_DIFFICULTY_SILVER", "UI_DIFFICULTY_GOLD",
                                             "UI_DIFFICULTY_PLATINUM", "UI_DIFFICULTY_NIOB"};
        for (int d = 0; d < hero_save_difficulties(h->summary); ++d) diffs.push_back(text(kKeys[d]));
        // Rotes Kreuz zum Löschen: im Original fragt es und löscht die Datei. Hier nur gezeigt; die Engine
        // schreibt und löscht keine Heldendateien (docs/abweichungen.md).
        if (assets_) ui.image(assets_->texture("GUI_MAIN_01.TGA"), RectI{165, 172, 16, 16}, RectF{680, 578, 16, 16});
        combo(ui, kIdListDifficulty, diff_bar, diffs, difficulty_);
    }
    const WidgetResult back = button(ui, kIdListBack, hero_back_rect(), text("UI_NET_BACK"));
    const WidgetResult start = button(ui, kIdListStart, hero_start_rect(), text("1029"), h != nullptr);
    if (h) combo_popup(ui, kIdListDifficulty, diff_bar, diffs, &difficulty_);
    if (start.clicked && h) {
        FrontendEvent e;
        e.kind = FrontendEvent::Kind::StartGame;
        e.hero_class = h->summary.hero_class;
        e.difficulty = difficulty_;
        e.underworld_campaign = true;
        e.name = h->summary.name;
        e.hero_file = h->path;
        emit(e);
        progress_ = 0;
        open(Screen::Loading);
        return;
    }
    if (back.clicked || in.key_escape) open(Screen::Main);
}

}  // namespace sacred
