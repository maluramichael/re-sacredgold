#include "ui/widgets.h"

#include <cmath>

#include "gfx/renderer.h"

namespace sacred {
namespace {

constexpr uint32_t kWhite = 0xffffffffu;
constexpr uint32_t kLit = 0xffffff80u;   // (255, 255, 128), menus.md "The choice of the hero"
constexpr uint32_t kGrey = 0xff7f7f7fu;  // (127, 127, 127)
constexpr uint32_t kListYellow = 0xffffff00u;

}  // namespace

TextStyle style_font1() {
    TextStyle s;
    s.face = FontFace::Antiqua;
    s.size = float(original_font_pixels(1));
    return s;
}

TextStyle style_font3() {
    TextStyle s;
    s.face = FontFace::Antiqua;
    s.size = float(original_font_pixels(3));
    return s;
}

TextStyle style_font7() {
    TextStyle s;
    s.face = FontFace::Antiqua;
    s.size = float(original_font_pixels(7));
    return s;
}

WidgetResult button_behavior(Ui& ui, int id, const RectF& v, bool enabled) {
    WidgetResult r;
    if (!enabled) {
        r.state = WidgetState::Disabled;
        return r;
    }
    const bool over = ui.hover(v);
    const UiInput& in = ui.input();
    if (over && in.mouse_pressed && !ui.blocked() && !ui.click_used()) {
        ui.set_active(id);
        ui.use_click();
    }
    if (ui.active() == id && in.mouse_released && over) r.clicked = true;
    if (ui.active() == id && in.mouse_down && over)
        r.state = WidgetState::Pressed;
    else if (over)
        r.state = WidgetState::Hover;
    return r;
}

void draw_button(Ui& ui, const RectF& v, const std::string& label, WidgetState state, float dy) {
    // Gedrückt gleich normal: das Original gibt dieselben Bilder für beide (Exe 0x72B460 bei 0x71987D).
    ui.piece(280, v.x - 45, v.y, 45, v.h);
    ui.piece(281, v.x, v.y, v.w, v.h);
    ui.piece(282, v.x + v.w, v.y, 46, v.h);
    TextStyle st = style_font1();
    st.color = state == WidgetState::Disabled ? kGrey : (state == WidgetState::Normal ? kWhite : kLit);
    const float feet = v.y + dy + std::floor(v.h / 2) + 8;
    ui.text_fit(label, st, TextSlot{v.x + v.w / 2, feet, v.w + 30});
}

WidgetResult button(Ui& ui, int id, const RectF& v, const std::string& label, bool enabled, float dy) {
    const WidgetResult r = button_behavior(ui, id, v, enabled);
    draw_button(ui, v, label, r.state, dy);
    return r;
}

void draw_frame(Ui& ui, const RectF& box) {
    // Lage der Stücke aus OpenSacred menus.md ("The choice of the hero": Krone, Ecken, zwölf Kanten oben und
    // unten ab 12 Zeilen unter dem Kästchen, Seiten links so breit wie die Ecken, rechts ab 15 Spalten
    // außerhalb), die genauen Versätze aus den Stückgrößen der Bildtabelle abgeleitet (vermutet).
    const float x0 = box.x, y0 = box.y, x1 = box.x + box.w, y1 = box.y + box.h, cx = box.x + box.w / 2;
    const int across = int(box.w / 32), down = int((box.h + 44) / 32) - 1;  // Exe 0x73ADC0
    ui.piece(314, cx - 32, y0 - 44);
    ui.piece(315, cx, y0 - 44);
    ui.piece(316, cx - 32, y1);
    ui.piece(317, cx, y1);
    ui.piece(318, x0 - 41, y0 - 44);
    ui.piece(319, x1, y0 - 44);
    ui.piece(320, x0 - 41, y1);
    ui.piece(321, x1, y1);
    for (int i = 0; i < across; ++i) {
        ui.piece(311, x0 + float(i) * 32, y0 - 44);
        ui.piece(313, x0 + float(i) * 32, y1 + 12);
    }
    for (int j = 0; j < down; ++j) {
        ui.piece(310, x0 - 41, y0 + float(j) * 32);
        ui.piece(312, x1 + 15, y0 + float(j) * 32);
    }
}

void draw_title_bar(Ui& ui, float x, float y, float w, const std::string& title) {
    // OpenSacred menus.md "The panels, the background and the buttons' looks": 342 links, 343 ab x + 32 alle
    // 32 Spalten floor((w - 64) / 32) + 1 mal, 344 an das rechte Ende.
    ui.piece(342, x, y);
    const int n = int(std::floor((w - 64) / 32)) + 1;
    for (int i = 0; i < n; ++i) ui.piece(343, x + 32 + float(i) * 32, y);
    ui.piece(344, x + w - 32, y);
    TextStyle st = style_font7();
    // Zeile ab Leiste + 2, Grundlinie also + 12 (Oberlänge 10): gemessen an den sechs Leisten der Optionen und den
    // zwei des Fensters der Spielstände (Orakel menus/m08, m07).
    ui.text(title, st, x + w / 2, y + 12, TextAlign::Center);
}

void draw_separator(Ui& ui, float x, float y, float w) {
    ui.piece(296, x, y);
    const int n = int(std::floor((w - 64) / 32)) + 1;  // Exe 0x73AE85: (W - rechts - links) / mitte + 1
    for (int i = 0; i < n; ++i) ui.piece(294, x + 32 + float(i) * 32, y);
    ui.piece(297, x + w - 32, y);
}

std::string field_tail(Ui& ui, const std::string& text, const TextStyle& st, float width) {
    size_t from = 0;
    while (from < text.size() && ui.text_width(text.substr(from), st) > width) next_codepoint(text, from);
    return text.substr(from);
}

void draw_field(Ui& ui, const RectF& v, const std::string& text, bool caret, bool editable) {
    ui.piece(editable ? 331 : 332, v.x - 31, v.y, 31, v.h);
    ui.piece(333, v.x, v.y, v.w, v.h);
    ui.piece(334, v.x + v.w, v.y, 31, v.h);
    if (!ui.renderer()) return;
    TextStyle st = style_font1();
    st.literal = true;
    // Breite für den Text ohne Einfügemarke, an Bildern des Originals mit 63 Zeichen abgelesen (die Marke darf
    // über den rechten Rand hinausstehen).
    const std::string shown = field_tail(ui, text, st, v.w - 2);
    ui.text(caret ? shown + "_" : shown, st, v.x + 5, v.y + 16, TextAlign::Left);
}

WidgetResult tick(Ui& ui, int id, float x, float y, bool* value) {
    const RectF v{x, y, 35, 36};
    WidgetResult r;
    const bool over = ui.hover(v);
    const UiInput& in = ui.input();
    // Wie das Original schaltet der Haken beim Drücken um (menus.md "How the controls work").
    if (over && in.mouse_pressed && !ui.blocked() && !ui.click_used()) {
        ui.use_click();
        ui.set_active(id);
        *value = !*value;
        r.clicked = true;
    }
    r.state = over ? WidgetState::Hover : WidgetState::Normal;
    ui.piece(*value ? 323 : 272, x, y);
    if (over) draw_glow(ui, *value ? 323 : 272, x, y);
    return r;
}

bool radio(Ui& ui, int id, float x, float y, int index, int* selected) {
    const RectF v{x, y, 35, 36};
    const bool over = ui.hover(v);
    bool changed = false;
    if (over && ui.input().mouse_pressed && !ui.blocked() && !ui.click_used()) {
        ui.use_click();
        ui.set_active(id);
        changed = *selected != index;
        *selected = index;
    }
    const int piece = *selected == index ? 323 : 272;
    ui.piece(piece, x, y);
    if (over) draw_glow(ui, piece, x, y);
    return changed;
}

void draw_glow(Ui& ui, int piece, float x, float y) {
    // Exe 0x732220: 49 Kopien im Raster -6 bis 6 (Schritt 2), je Alpha 3 (ftol(0,3 * 12,75)), additiv, nach dem Bild.
    for (int dy = -6; dy <= 6; dy += 2)
        for (int dx = -6; dx <= 6; dx += 2)
            ui.piece(piece, x + float(dx), y + float(dy), 0, 0, 0x03ffffffu, BlendMode::Additive);
}

bool slider(Ui& ui, int id, const RectF& v, int positions, float* value) {
    const float before = *value;
    const float inner_x = v.x + 52, inner_w = v.w - 107;
    const RectF minus{v.x, v.y, 37, 37}, plus{v.x + v.w - 40, v.y, 40, 37};
    const UiInput& in = ui.input();
    const float step = positions > 0 ? 1.0f / float(positions) : 0.01f;
    if (ui.hover(v) && in.mouse_pressed && !ui.blocked() && !ui.click_used()) {
        ui.use_click();
        ui.set_active(id);
        if (ui.hover(minus))
            *value -= step;
        else if (ui.hover(plus))
            *value += step;
        else
            *value = (ui.mouse_vx() - inner_x) / inner_w;
    } else if (ui.active() == id && in.mouse_down && ui.mouse_known()) {
        // Gehaltene Maus: "-" und "+" drücken in jedem Bild erneut (Exe 0x752670), sonst ziehen.
        if (ui.hover(minus))
            *value -= step;
        else if (ui.hover(plus))
            *value += step;
        else
            *value = (ui.mouse_vx() - inner_x) / inner_w;
    }
    if (*value < 0) *value = 0;
    if (*value > 1) *value = 1;
    if (positions > 0) *value = std::floor(*value * float(positions) + 0.5f) / float(positions);
    ui.piece(264, v.x + 37, v.y, v.w - 77, 37);
    ui.piece(263, v.x, v.y);
    ui.piece(265, v.x + v.w - 40, v.y);
    // Knauf bei x + 52 + trunc(f * (w - 107) - 15), Oberkante des Reglers (Exe 0x75300D).
    ui.piece(262, v.x + 52 + std::trunc(*value * inner_w - 15), v.y);
    return *value != before;
}

WidgetResult combo(Ui& ui, int id, const RectF& bar, const std::vector<std::string>& items, int index) {
    // Druck auf die Leiste oder in die 36 Spalten links und rechts davon öffnet (menus.md, cUI_Combobox).
    const RectF hit{bar.x - 36, bar.y, bar.w + 72, bar.h};
    WidgetResult r = button_behavior(ui, id, hit, true);
    if (ui.active() == id && ui.input().mouse_pressed && ui.popup() == 0) ui.set_popup(id);
    ui.piece(281, bar.x, bar.y, bar.w, bar.h);
    ui.piece(324, bar.x - 38, bar.y, 40, bar.h);
    ui.piece(325, bar.x + bar.w - 2, bar.y, 40, bar.h);
    TextStyle st = style_font1();
    st.color = r.state == WidgetState::Hover ? kLit : kWhite;
    if (index >= 0 && size_t(index) < items.size())
        ui.text_fit(items[size_t(index)], st,
                    TextSlot{bar.x + bar.w / 2, bar.y + std::floor(bar.h / 2) + 3, bar.w - 8});
    return r;
}

bool combo_popup(Ui& ui, int id, const RectF& bar, const std::vector<std::string>& items, int* index) {
    if (ui.popup() != id) return false;
    const float box_y = bar.y + 28;
    const RectF box{bar.x - 8, box_y, bar.w + 16, 8 + 20 * float(items.size()) + 2 * float(items.size())};
    ui.fill(box, 0xaf1f1f1fu);
    const UiInput& in = ui.input();
    int under = -1;
    for (size_t k = 0; k < items.size(); ++k) {
        const float base = bar.y + 46 + 22 * float(k);
        const RectF row{box.x, base - 17, box.w, 22};
        if (ui.hover(row)) under = int(k);
        TextStyle st = style_font1();
        st.color = ui.hover(row) ? kListYellow : kWhite;
        ui.text_fit(items[k], st, TextSlot{bar.x + bar.w / 2, base, bar.w + 8});
    }
    bool changed = false;
    // Die offene Liste nimmt jeden Druck (der öffnende Druck des Bildes zählt nicht).
    if (in.mouse_pressed && !(ui.active() == id && ui.click_used())) {
        if (under >= 0 && under != *index) {
            *index = under;
            changed = true;
        }
        ui.set_popup(0);
        ui.use_click();
        ui.set_active(-1);
    }
    return changed;
}

TextStyle style_menu_item() {
    // Carolingia, goldener Verlauf (245, 192, 71) oben nach (138, 98, 30) unten, dunkle Kontur (OpenSacred
    // menus.md "The main menu", gesehen). Größe: OpenSacred nennt die Einträge "etwa 29 Pixel hoch" und
    // "Ancaria Campaign" 233 Pixel breit (Spalten 395 bis 628). Schrift 4 der Tabelle (Carolingia 20 Punkt,
    // 27 Pixel Geviert) gibt mit der Schrittregel des Originals 236 Pixel (tests/test_ui.cpp), also
    // vermutlich Schrift 4.
    TextStyle st;
    st.face = FontFace::Carolingia;
    st.size = float(original_font_pixels(4));
    st.color = 0xfff5c047u;
    st.color_bottom = 0xff8a621eu;
    st.outline = 0xe0140c04u;
    st.outline_width = 1.2f;
    return st;
}

void draw_menu_item(Ui& ui, const std::string& text, float cx, float cy, const MenuItemLook& look, TextureId glow) {
    TextStyle st = style_menu_item();
    if (look.lit && look.enabled) {
        st.color = 0xffffffffu;         // (255, 255, 255)
        st.color_bottom = 0xfffff7c5u;  // (255, 247, 197)
        const float w = ui.text_width(text, st);
        if (glow) ui.image(glow, RectI{0, 0, 64, 32}, RectF{cx - w / 2 - 28, cy - 22, w + 56, 44}, 0x70fff4d8u);
    } else if (!look.enabled) {
        // Eigene Festlegung: gesperrte Einträge blass (das Original hat in 2.28 keine gesperrten Einträge).
        st.color = 0xff8c8070u;
        st.color_bottom = 0xff4c4438u;
    }
    // Grundlinie 2 Pixel über der Mitte der Großbuchstaben: in Bildern des Originals 2.28 (Hauptmenü, Video
    // VRN2OlSrp4s, 960x720) stehen alle Zeilen 1,4 bis 2,3 Pixel höher als mit cy + cap / 2 (docs/module-ui.md).
    const float cap = ui.cap_height(st);
    ui.text(text, st, cx, std::floor(cy + cap / 2 + 0.5f) - 2.0f, TextAlign::Center,
            look.alpha * (look.enabled ? 1.0f : 0.7f));
}

}  // namespace sacred
