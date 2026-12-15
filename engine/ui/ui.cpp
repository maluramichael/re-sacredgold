#include "ui/ui.h"

#include <cmath>

#include "assets/texture.h"
#include "gfx/renderer.h"

namespace sacred {
namespace {

// Einträge der Interface-Bildtabelle (VA 0x9ECEB0 + 0x54 * Nummer), am 05.12.2026 an der GOG-Exe gelesen.
// Werte unverändert aus der Exe (links, oben, rechts, unten); die Zuordnung zu Knöpfen, Rahmen und Reglern
// folgt OpenSacred docs/re/menus.md ("The choice of the hero", "The options window").
const UiPiece kPieces[] = {
    // Rahmen der Tooltips und Dialogfenster (cUI_Tooltip, OpenSacred interface.md "The tooltip"): 21 oben und unten,
    // 34 links und rechts, 55 Ecke; 1055, 2055, 3055 dieselbe Ecke nach rechts, nach unten und beides gedreht.
    {21, "GUI_MAIN_03.TGA", 224, 0, 255, 5},
    {34, "GUI_MAIN_03.TGA", 120, 112, 125, 143},
    {55, "GUI_MAIN_02.TGA", 114, 180, 151, 197},
    {1055, "GUI_MAIN_02.TGA", 151, 180, 114, 197},
    {2055, "GUI_MAIN_02.TGA", 114, 197, 151, 180},
    {3055, "GUI_MAIN_02.TGA", 151, 197, 114, 180},
    // Fenster der Spielstände (menus.md "The saves' window"): Laufleiste, Feldende, Platte des leeren Schnellspeichers.
    {286, "GUI_MAIN_12.TGA", 1, 225, 28, 254},   // Laufleiste: Griff
    {287, "GUI_MAIN_12.TGA", 1, 120, 28, 152},   // Pfeil hoch
    {288, "GUI_MAIN_12.TGA", 1, 155, 28, 184},   // Bahn
    {289, "GUI_MAIN_12.TGA", 1, 187, 28, 223},   // Pfeil runter
    {332, "GUI_MAIN_13.TGA", 97, 118, 66, 143},  // Eingabefeld nur lesen: linkes Ende (gespiegeltes 334)
    {1511, "UI_SL_QUICKSAVE1.TGA", 0, 0, 255, 127},
    {1512, "UI_SL_QUICKSAVE1.TGA", 0, 128, 255, 255},
    {1513, "UI_SL_QUICKSAVE2.TGA", 0, 0, 156, 127},
    {262, "GUI_MAIN_12.TGA", 121, 1, 150, 37},   // Regler: Knauf
    {263, "GUI_MAIN_12.TGA", 1, 1, 37, 37},      // Regler: "-"
    {264, "GUI_MAIN_12.TGA", 40, 1, 77, 37},     // Regler: Schiene
    {265, "GUI_MAIN_12.TGA", 80, 1, 119, 37},    // Regler: "+"
    {272, "GUI_MAIN_12.TGA", 1, 77, 35, 112},    // Haken aus (blaue Kugel)
    {276, "GUI_MAIN_12.TGA", 147, 57, 188, 98},  // Auswahlecken
    {277, "GUI_MAIN_12.TGA", 147, 98, 188, 57},
    {278, "GUI_MAIN_12.TGA", 188, 57, 147, 98},
    {279, "GUI_MAIN_12.TGA", 188, 98, 147, 57},
    {280, "GUI_MAIN_12.TGA", 1, 39, 45, 75},       // Knopf links
    {281, "GUI_MAIN_12.TGA", 47, 39, 84, 75},      // Knopf Mitte (gestreckt)
    {282, "GUI_MAIN_12.TGA", 88, 39, 133, 75},     // Knopf rechts
    {294, "GUI_MAIN_12.TGA", 173, 1, 204, 17},     // Trennleiste Mitte
    {296, "GUI_MAIN_12.TGA", 152, 19, 183, 35},    // Trennleiste links
    {297, "GUI_MAIN_12.TGA", 185, 19, 216, 35},    // Trennleiste rechts
    {310, "GUI_MAIN_12.TGA", 148, 223, 188, 254},  // Rahmen: Seite links
    {311, "GUI_MAIN_12.TGA", 190, 178, 221, 221},  // Rahmen: Kante oben
    {312, "GUI_MAIN_12.TGA", 173, 223, 148, 254},  // Rahmen: Seite rechts (gespiegelt)
    {313, "GUI_MAIN_12.TGA", 190, 209, 221, 178},  // Rahmen: Kante unten (gespiegelt)
    {314, "GUI_MAIN_12.TGA", 223, 178, 254, 221},  // Rahmen: Krone oben links
    {315, "GUI_MAIN_12.TGA", 254, 178, 223, 221},  // Krone oben rechts
    {316, "GUI_MAIN_12.TGA", 223, 221, 254, 178},  // Krone unten links
    {317, "GUI_MAIN_12.TGA", 254, 221, 223, 178},  // Krone unten rechts
    {318, "GUI_MAIN_12.TGA", 148, 178, 188, 221},  // Ecke oben links
    {319, "GUI_MAIN_12.TGA", 188, 178, 148, 221},  // Ecke oben rechts
    {320, "GUI_MAIN_12.TGA", 148, 221, 188, 178},  // Ecke unten links
    {321, "GUI_MAIN_12.TGA", 188, 221, 148, 178},  // Ecke unten rechts
    {323, "GUI_MAIN_12.TGA", 220, 58, 254, 93},    // Haken an (Kugel mit Haken)
    {324, "GUI_MAIN_12.TGA", 66, 218, 105, 254},   // Klappliste: Knopf links
    {325, "GUI_MAIN_12.TGA", 66, 180, 105, 216},   // Klappliste: Knopf rechts
    {331, "GUI_MAIN_13.TGA", 1, 118, 31, 143},     // Eingabefeld: Wappen links
    {333, "GUI_MAIN_13.TGA", 33, 118, 63, 143},    // Eingabefeld: Mitte
    {334, "GUI_MAIN_13.TGA", 66, 118, 97, 143},    // Eingabefeld: rechts
    {342, "GUI_MAIN_13.TGA", 165, 63, 196, 94},    // Titelleiste links
    {343, "GUI_MAIN_13.TGA", 66, 63, 97, 94},      // Titelleiste Mitte
    {344, "GUI_MAIN_13.TGA", 198, 63, 229, 94},    // Titelleiste rechts
};

}  // namespace

float UiPiece::width() const {
    return r >= l ? r - l + 1 : l - (r + 1);
}
float UiPiece::height() const {
    return b >= t ? b - t + 1 : t - (b + 1);
}

const UiPiece* UiImages::piece(int index) {
    for (const UiPiece& p : kPieces)
        if (p.index == index) return &p;
    return nullptr;
}

bool UiImages::load(const TextureArchive& tex, Renderer& r) {
    bool ok = true;
    for (const UiPiece& p : kPieces) {
        if (atlases_.count(p.atlas)) continue;
        const int i = tex.find(p.atlas);
        TextureId id = 0;
        if (i >= 0) id = r.create_texture(tex.decode(uint32_t(i)));
        if (!id) ok = false;
        atlases_[p.atlas] = id;
    }
    return ok;
}

TextureId UiImages::atlas(const char* name) const {
    auto it = atlases_.find(name);
    return it == atlases_.end() ? 0 : it->second;
}

void Ui::begin(Renderer* r, const UiScale& scale, const UiInput& in) {
    r_ = r;
    scale_ = scale;
    in_ = in;
    click_used_ = false;
    popup_blocks_ = popup_ != 0;
    if (!in_.mouse_down && !in_.mouse_released) active_ = 0;
}

bool Ui::hover(const RectF& v, Anchor a) const {
    if (!mouse_known()) return false;
    const RectF s = scale_.place(v, a);
    return in_.mouse_x >= s.x && in_.mouse_x < s.x + s.w && in_.mouse_y >= s.y && in_.mouse_y < s.y + s.h;
}

float Ui::mouse_vx() const {
    float vx = 0, vy = 0;
    scale_.to_virtual(in_.mouse_x, in_.mouse_y, vx, vy);
    return vx;
}

float Ui::mouse_vy() const {
    float vx = 0, vy = 0;
    scale_.to_virtual(in_.mouse_x, in_.mouse_y, vx, vy);
    return vy;
}

void Ui::fill(const RectF& v, uint32_t color, Anchor a, BlendMode blend) {
    if (r_) r_->fill_rect(scale_.place(v, a), color, blend);
}

void Ui::image(TextureId tex, const RectI& src, const RectF& v, uint32_t color, Anchor a, BlendMode blend) {
    if (r_ && tex) r_->draw_sprite(tex, src, scale_.place(v, a), color, blend);
}

void Ui::piece(int index, float x, float y, float w, float h, uint32_t color, BlendMode blend) {
    if (!r_ || !images_) return;
    const UiPiece* p = UiImages::piece(index);
    if (!p) return;
    const TextureId tex = images_->atlas(p->atlas);
    if (!tex) return;
    if (w <= 0) w = p->width();
    if (h <= 0) h = p->height();
    const RectF s = scale_.place(RectF{x, y, w, h});
    // Normal gerichtete Stücke zeigen die Texel links bis rechts. Gespiegelte (rechts < links bzw. unten < oben)
    // zeigen am Pixel k den Texel links - k: die Exe beginnt bei links/256 (0x761580) und tastet an der Pixelecke ab,
    // vom Texelrand aus liegt das Bild also einen Texel weiter. Am Orakel gemessen (menus/m08, Eckstücke 319 bis 321),
    // nur der erste Pixel genau auf der Texelgrenze rundet dort je nach Lage auf links oder links - 1.
    const bool mx = p->r < p->l, my = p->b < p->t;
    const float u0 = (p->l + (mx ? 1 : 0)) / 256.0f, v0 = (p->t + (my ? 1 : 0)) / 256.0f;
    const float u1 = (p->r + (mx ? 2 : 1)) / 256.0f, v1 = (p->b + (my ? 2 : 1)) / 256.0f;
    Vertex q[6];
    auto set = [&](Vertex& vt, float px, float py, float u, float vv) {
        vt.x = px;
        vt.y = py;
        vt.z = 0;
        vt.u = u;
        vt.v = vv;
        vt.color = color;
    };
    set(q[0], s.x, s.y, u0, v0);
    set(q[1], s.x + s.w, s.y, u1, v0);
    set(q[2], s.x + s.w, s.y + s.h, u1, v1);
    q[3] = q[0];
    q[4] = q[2];
    set(q[5], s.x, s.y + s.h, u0, v1);
    r_->draw_triangles(tex, q, 6, blend, DepthMode::Off);
}

void Ui::text(const std::string& s, const TextStyle& st, float vx, float vbaseline, TextAlign align, float alpha,
              Anchor a) {
    if (!r_) return;
    const RectF p = scale_.place(RectF{vx, vbaseline, 0, 0}, a);
    text_.draw(r_, s, st, scale_.scale, p.x, std::floor(p.y + 0.5f), align, alpha);
}

TextStyle Ui::fitted(const std::string& s, TextStyle st, float max_w) {
    constexpr float kMinShare = 0.6f;
    const float size = st.size;
    float w = text_width(s, st);
    if (w <= max_w || max_w <= 0) return st;
    st.letter_spacing = 0;
    w = text_width(s, st);
    for (int i = 0; i < 3 && w > max_w;
         ++i) {  // die Breite folgt der Größe fast linear, Rundung der Glyphen braucht Nachlauf
        st.size = std::fmax(size * kMinShare, st.size * max_w / w * 0.99f);
        w = text_width(s, st);
    }
    return st;
}

void Ui::text_fit(const std::string& s, const TextStyle& st, const TextSlot& slot) {
    text(s, fitted(s, st, slot.width), slot.x, slot.baseline, slot.align, slot.alpha, slot.anchor);
}

float Ui::text_width(const std::string& s, const TextStyle& st) {
    return text_.width(s, st, scale_.scale) / scale_.scale;
}

float Ui::cap_height(const TextStyle& st) {
    return float(text_.font(st, scale_.scale).cap_height()) / scale_.scale;
}

Image make_soft_rect(int w, int h, float edge) {
    Image img(w, h);
    auto ramp = [](float d) {  // d: Abstand vom Rand in Bruchteilen, 0 außen .. 1 innen
        d = d < 0 ? 0 : (d > 1 ? 1 : d);
        return d * d * (3 - 2 * d);
    };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const float fx = (std::fmin(float(x) + 0.5f, float(w) - float(x) - 0.5f)) / (float(w) * 0.5f * edge);
            const float fy = (std::fmin(float(y) + 0.5f, float(h) - float(y) - 0.5f)) / (float(h) * 0.5f * edge);
            const float a = ramp(fx) * ramp(fy);
            img.at(x, y) = uint32_t(std::lround(a * 255.0f)) << 24 | 0x00ffffffu;
        }
    return img;
}

}  // namespace sacred
