// Renderer (engine/gfx) ohne Spieldaten: Einpassen mit Rändern, Oberflächenskalierung, Software-Rasterer
// (Abdeckung, Clipping, Mischung, Z-Puffer, Skalierung) und, falls Direct3D 9 da ist, derselbe Ablauf über
// D3D9 in einem unsichtbaren Fenster mit Bildvergleich gegen den Software-Pfad.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>

#include "check.h"
#include "core/background.h"
#include "core/image.h"
#include "gfx/renderer.h"
#include "gfx/soft_renderer.h"
#include "gfx/viewport.h"
#include "platform/window.h"
#include "ui/settings.h"
#include "ui/ui.h"

using namespace sacred;
using sacred::test::check;

namespace {

bool same_rect(const RectI& r, int x, int y, int w, int h) {
    return r.x == x && r.y == y && r.w == w && r.h == h;
}
bool approx(float a, float b) {
    return std::fabs(a - b) < 0.01f;
}
// Four neighbouring buttons with odd edges, so that at 1.5 the edges fall between two pixels.
constexpr uint32_t kButtonGround = 0xff000000u;
struct TestButton {
    RectF rect;
    uint32_t color = 0;
};
constexpr TestButton kButtons[] = {{{3, 5, 31, 17}, 0xffff0000u},
                                   {{34, 5, 20, 17}, 0xff00ff00u},
                                   {{3, 22, 31, 9}, 0xff0000ffu},
                                   {{101, 70, 1, 1}, 0xffffffffu}};

// The rasterizer rounds corners to 1/16 pixel: an edge closer than half of that to the centre of the pixel, but not on
// it, may be painted on the other side of the centre.
bool rounded_edge(const UiScale& us, Anchor anchor, const UiInput& in) {
    const auto close = [](float edge, float centre) {
        const float d = std::fabs(edge - centre);
        return d > 0 && d <= 1.0f / 32;
    };
    for (const TestButton& b : kButtons) {
        const RectF s = us.place(b.rect, anchor);
        if (close(s.x, in.mouse_x) || close(s.x + s.w, in.mouse_x) || close(s.y, in.mouse_y) ||
            close(s.y + s.h, in.mouse_y))
            return true;
    }
    return false;
}

// Color of the button that the pointer hits, the ground if none.
uint32_t hit_color(const Ui& ui, Anchor anchor) {
    uint32_t hit = kButtonGround;
    for (const TestButton& b : kButtons)
        if (ui.hover(b.rect, anchor)) hit = b.color;
    return hit;
}

// Paints the buttons and counts the window pixels where the pointer hits something else than what is painted there.
int pixels_hit_wrong(int w, int h, const UiScale& us, Anchor anchor) {
    FontCache fonts;
    SoftRenderer r(w, h);
    Ui ui(fonts);
    r.begin_frame(kButtonGround);
    ui.begin(&r, us, UiInput{});
    for (const TestButton& b : kButtons) ui.fill(b.rect, b.color, anchor, BlendMode::Opaque);
    r.end_frame(nullptr);
    int wrong = 0;
    for (int i = 0; i < w * h; ++i) {
        const int x = i % w, y = i / w;
        UiInput in;
        in.mouse_x = pointer_in_picture(x, w, w);
        in.mouse_y = pointer_in_picture(y, h, h);
        ui.begin(nullptr, us, in);
        if (hit_color(ui, anchor) != r.target().at(x, y) && !rounded_edge(us, anchor, in)) ++wrong;
    }
    return wrong;
}
int max_channel_diff(uint32_t a, uint32_t b) {
    int m = 0;
    for (int s = 0; s < 24; s += 8) {
        const int d = std::abs(int((a >> s) & 255) - int((b >> s) & 255));
        m = d > m ? d : m;
    }
    return m;
}

Vertex vtx(float x, float y, float z, float u, float v, uint32_t c) {
    Vertex p;
    p.x = x;
    p.y = y;
    p.z = z;
    p.u = u;
    p.v = v;
    p.color = c;
    return p;
}

// Bild aus vier Farben (2x2), für Skalierung und Filter.
Image quad_colors() {
    Image img(2, 2);
    img.at(0, 0) = 0xffff0000u;
    img.at(1, 0) = 0xff00ff00u;
    img.at(0, 1) = 0xff0000ffu;
    img.at(1, 1) = 0xffffffffu;
    return img;
}

// Gemeinsame Szene für den Vergleich D3D9 gegen Software (Größe 160x120).
void draw_reference_scene(Renderer& r, TextureId tex, TextureId tex4444) {
    r.set_filter(TextureFilter::Point);
    r.fill_rect(RectF{8, 8, 40, 30}, 0xffc04020u, BlendMode::Opaque);
    r.fill_rect(RectF{28, 20, 40, 30}, 0x80ffffffu, BlendMode::Alpha);
    r.fill_rect(RectF{50, 8, 30, 30}, 0xff406080u, BlendMode::Additive);
    r.fill_rect(RectF{60, 18, 30, 30}, 0x80ff8000u, BlendMode::Additive);
    r.draw_sprite(tex, RectI{0, 0, 2, 2}, RectF{96, 8, 32, 32}, 0xffffffffu, BlendMode::Opaque);
    r.draw_sprite(tex4444, RectI{0, 0, 2, 2}, RectF{130, 8, 24, 24}, 0xffffffffu, BlendMode::Opaque);
    // Zwei sich durchdringende Dreiecke mit Z.
    const Vertex a[3] = {vtx(10, 60, 0.2f, 0, 0, 0xffff0000u), vtx(90, 70, 0.8f, 0, 0, 0xffff0000u),
                         vtx(20, 110, 0.2f, 0, 0, 0xffff0000u)};
    const Vertex b[3] = {vtx(80, 55, 0.2f, 0, 0, 0xff00ff00u), vtx(15, 85, 0.6f, 0, 0, 0xff00ff00u),
                         vtx(85, 112, 0.2f, 0, 0, 0xff00ff00u)};
    r.draw_triangles(0, a, 3, BlendMode::Opaque, DepthMode::TestWrite);
    r.draw_triangles(0, b, 3, BlendMode::Opaque, DepthMode::TestWrite);
    // Clipping auf ein Feld rechts unten.
    RectI clip{100, 60, 40, 40};
    r.set_clip(&clip);
    r.fill_rect(RectF{90, 50, 70, 70}, 0xff2080ffu, BlendMode::Opaque);
    r.set_clip(nullptr);
    // Weltfarbe der Nacht über einem Streifen am unteren Rand, an dem keine feste Pixelprüfung liegt.
    r.fill_rect(RectF{0, 112, 160, 8}, 0xffc08040u, BlendMode::Opaque);
    r.fill_rect(RectF{0, 114, 160, 6}, 0xff68686au, BlendMode::Multiply);
}

}  // namespace

SACRED_TEST(gfx_letterbox) {
    check(same_rect(fit_letterbox(1024, 768, 1920, 1080), 240, 0, 1440, 1080), "4:3 in 1080p: Ränder links/rechts");
    check(same_rect(fit_letterbox(1280, 720, 3840, 2160), 0, 0, 3840, 2160), "16:9 in 4K füllt ganz");
    check(same_rect(fit_letterbox(1024, 768, 2560, 1080), 560, 0, 1440, 1080), "4:3 in 21:9 mittig");
    check(same_rect(fit_letterbox(2560, 1080, 1920, 1080), 0, 135, 1920, 810), "21:9 in 16:9: Ränder oben/unten");
    check(same_rect(fit_letterbox(320, 240, 1000, 800, true), 20, 40, 960, 720), "ganzzahlig 3x");
    check(fit_letterbox(0, 10, 100, 100).empty() && fit_letterbox(10, 10, 0, 100).empty(), "leere Größen");
}

SACRED_TEST(gfx_ui_scale) {
    const UiScale a = make_ui_scale(1920, 1080);
    check(approx(a.scale, 1.40625f) && approx(a.off_x, 240) && approx(a.off_y, 0),
          "1024x768 auf 1080p: Faktor 1,40625");
    const RectF full = a.place(RectF{0, 0, 1024, 768});
    check(approx(full.x, 240) && approx(full.y, 0) && approx(full.w, 1440) && approx(full.h, 1080),
          "Mitte: 4:3-Feld mittig");
    const UiScale w = make_ui_scale(2560, 1080);
    const RectF bar = w.place(RectF{112, 672, 800, 96}, Anchor::Bottom);
    check(approx(bar.x, 717.5f) && approx(bar.y + bar.h, 1080), "21:9: Leiste unten mittig am unteren Rand");
    const RectF map = w.place(RectF{864, 16, 144, 144}, Anchor::TopRight);
    check(approx(map.x + map.w, 2560 - 16 * w.scale) && approx(map.y, 16 * w.scale), "21:9: Karte oben rechts am Rand");
    const RectF tl = w.place(RectF{16, 16, 10, 10}, Anchor::TopLeft);
    check(approx(tl.x, 16 * w.scale) && approx(tl.y, 16 * w.scale), "21:9: oben links am Rand");
    const UiScale k = make_ui_scale(3840, 2160, 1024, 768, true);
    // Ganzzahlig wird gerundet (2,81 -> 3); 3 x 768 = 2304 ragt um 144 Zeilen (6,7 %) über, oben und unten je 72.
    check(approx(k.scale, 3) && approx(k.off_x, 384) && approx(k.off_y, -72), "4K ganzzahlig: Faktor 3, mittig");
    float vx = 0, vy = 0;
    a.to_virtual(240 + 512 * a.scale, 384 * a.scale, vx, vy);
    check(approx(vx, 512) && approx(vy, 384), "Mauspunkt zurück in virtuelle Koordinaten");
    check(approx(make_ui_scale(3840, 2160, 1024, 768, false, 2).scale, 2), "Faktor nach oben begrenzt");
    // Vorgabe 1,5 (UiSettings::ui_scale): auch ganzzahlig nie darüber, darunter bleibt das Einpassen.
    const UiSettings def;
    check(approx(def.ui_scale, 1.5f), "Vorgabe der Oberflächengröße 1,5");
    constexpr bool kWhole = true, kFitted = false;
    check(approx(make_ui_scale(2560, 1440, 1024, 768, kFitted, def.ui_scale).scale, 1.5f) &&
              approx(make_ui_scale(3840, 2160, 1024, 768, kWhole, def.ui_scale).scale, 1.5f),
          "2560x1440 und 4K: 1,5, auch im ganzzahligen Modus");
    check(approx(make_ui_scale(1920, 1080, 1024, 768, kFitted, def.ui_scale).scale, 1080.0f / 768.0f),
          "1920x1080: Einpassen (1,41) liegt unter dem Höchstfaktor");
}

// SAC-5597: the button under the pointer is the one painted there, for every pixel of the window.
SACRED_TEST(gfx_pointer_hits_the_pixel_shown) {
    const int sizes[][2] = {{192, 144}, {193, 147}, {128, 96}, {101, 77}, {180, 101}, {256, 192}};
    for (const auto& size : sizes) {
        const UiScale us = make_ui_scale(size[0], size[1], 128, 96);
        for (const Anchor anchor : {Anchor::Center, Anchor::TopLeft, Anchor::BottomRight}) {
            const int wrong = pixels_hit_wrong(size[0], size[1], us, anchor);
            char what[120];
            std::snprintf(what, sizeof(what), "%dx%d, scale %.3f, anchor %d: %d pixels hit another button", size[0],
                          size[1], double(us.scale), int(anchor), wrong);
            check(wrong == 0, what);
        }
    }
    // Scale 1.5: the button from 3 to 34 covers 4.5 to 51, so the pixels 4 (its centre is the edge) to 50.
    const UiScale us = make_ui_scale(192, 144, 128, 96);
    float vx = 0, vy = 0;
    us.to_virtual(pointer_in_picture(4, 192, 192), pointer_in_picture(7, 144, 144), vx, vy);
    check(approx(us.scale, 1.5f) && int(vx) == 3 && int(vy) == 5, "scale 1.5: window pixel (4, 7) is (3, 5)");
    check(approx(pointer_in_picture(10, 100, 200), 21), "window half as large as the picture: centre of the pixel");
    check(approx(pointer_pixel(pointer_in_picture(10, 100, 100)), 10), "the pointer is drawn at the whole pixel");
}

SACRED_TEST(gfx_soft_blend) {
    check(blend_pixel(0xff000000u, 0x80ffffffu, BlendMode::Alpha) == 0xff808080u, "Alpha 50 Prozent weiß über schwarz");
    check(blend_pixel(0xff102030u, 0x00ffffffu, BlendMode::Alpha) == 0xff102030u, "Alpha 0 lässt Ziel");
    check(blend_pixel(0xffc0c0c0u, 0xff808080u, BlendMode::Additive) == 0xffffffffu, "additiv sättigt bei 255");
    check(blend_pixel(0xff101010u, 0x80202020u, BlendMode::Additive) == 0xff202020u, "additiv mit Alpha gewichtet");
    check(blend_pixel(0xff123456u, 0x00abcdefu, BlendMode::Opaque) == 0xffabcdefu, "deckend ersetzt, Alpha egal");
    check(blend_pixel(0xffff8040u, 0xff68686au, BlendMode::Multiply) == 0xff68341bu,
          "multiplizierend: Ziel mal Quelle");
    check(modulate(0xff808080u, 0x80ffffffu) == 0x80808080u, "Texel mal Farbe");
    Image q(1, 1, 0x12345678u);
    quantize_4444(q);
    check(q.at(0, 0) == 0x11335577u, "Rundung auf A4R4G4B4");
}

// Kopfloser Autopilot (#3704): ohne Rastern bleibt der Bildspeicher stehen.
SACRED_TEST(gfx_soft_raster_off) {
    SoftRenderer r(8, 8);
    r.begin_frame(0xff000000u);
    r.set_raster(false);
    r.begin_frame(0xff0000ffu);
    r.fill_rect(RectF{0, 0, 8, 8}, 0xffff0000u, BlendMode::Opaque);
    check(r.target().at(4, 4) == 0xff000000u, "aus: weder Löschen noch Zeichnen");
    r.set_raster(true);
    r.fill_rect(RectF{0, 0, 8, 8}, 0xffff0000u, BlendMode::Opaque);
    check(r.target().at(4, 4) == 0xffff0000u, "an: wieder gezeichnet");
}

SACRED_TEST(gfx_soft_clip) {
    SoftRenderer r(64, 48);
    r.begin_frame(0xff000000u);
    r.fill_rect(RectF{0, 0, 64, 48}, 0xffff0000u, BlendMode::Opaque);
    RectI c{10, 12, 20, 16};
    r.set_clip(&c);
    r.fill_rect(RectF{-10, -10, 100, 100}, 0xff00ff00u, BlendMode::Opaque);
    r.set_clip(nullptr);
    int green = 0;
    for (uint32_t p : r.target().pixels) green += p == 0xff00ff00u;
    check(green == 20 * 16, "Clipping: genau das Feld 20x16 gefüllt");
    check(r.target().at(9, 12) == 0xffff0000u && r.target().at(10, 12) == 0xff00ff00u &&
              r.target().at(29, 27) == 0xff00ff00u && r.target().at(30, 27) == 0xffff0000u,
          "Clipping: Ränder des Felds");
    RectI outside{100, 100, 10, 10};
    r.set_clip(&outside);
    r.fill_rect(RectF{0, 0, 64, 48}, 0xff0000ffu, BlendMode::Opaque);
    r.set_clip(nullptr);
    check(r.target().at(0, 0) == 0xffff0000u, "Clipping außerhalb zeichnet nichts");
}

SACRED_TEST(gfx_soft_coverage) {
    // Halbdurchsichtiges Rechteck aus zwei Dreiecken: kein Pixel doppelt (sonst 0xC0 statt 0x80).
    SoftRenderer r(40, 30);
    r.begin_frame(0xff000000u);
    r.fill_rect(RectF{3, 4, 17, 13}, 0x80ffffffu, BlendMode::Alpha);
    int half = 0, other = 0;
    for (uint32_t p : r.target().pixels) {
        if (p == 0xff808080u)
            ++half;
        else if (p != 0xff000000u)
            ++other;
    }
    check(half == 17 * 13 && other == 0, "Rechteck 17x13: jedes Pixel genau einmal");
    // Fächer aus 13 Dreiecken um eine Mitte (schräge gemeinsame Kanten): keine Lücke, nichts doppelt.
    SoftRenderer f(64, 64);
    f.begin_frame(0xff000000u);
    const int n = 13;
    const float cx = 31.3f, cy = 32.7f, rad = 28;
    for (int i = 0; i < n; ++i) {
        const float a0 = float(i) * 6.2831853f / float(n), a1 = float(i + 1) * 6.2831853f / float(n);
        const Vertex t[3] = {vtx(cx, cy, 0, 0, 0, 0xff101010u),
                             vtx(cx + rad * std::cos(a0), cy + rad * std::sin(a0), 0, 0, 0, 0xff101010u),
                             vtx(cx + rad * std::cos(a1), cy + rad * std::sin(a1), 0, 0, 0, 0xff101010u)};
        f.draw_triangles(0, t, 3, BlendMode::Additive, DepthMode::Off);
    }
    int twice = 0, holes = 0;
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) {
            const uint32_t p = f.target().at(x, y);
            if (p != 0xff000000u && p != 0xff101010u) ++twice;
            const float dx = float(x) + 0.5f - cx, dy = float(y) + 0.5f - cy;
            if (std::sqrt(dx * dx + dy * dy) < rad * 0.95f && p == 0xff000000u) ++holes;
        }
    check(twice == 0, "Fächer: kein Pixel doppelt gemischt");
    check(holes == 0, "Fächer: keine Lücke an den gemeinsamen Kanten");
}

SACRED_TEST(gfx_soft_sprite_scaling) {
    SoftRenderer r(16, 16);
    const TextureId t = r.create_texture(quad_colors());
    int tw = 0, th = 0;
    check(t != 0 && r.texture_size(t, tw, th) && tw == 2 && th == 2, "Textur angelegt");
    r.begin_frame(0xff000000u);
    r.set_filter(TextureFilter::Point);
    r.draw_sprite(t, RectI{0, 0, 2, 2}, RectF{0, 0, 8, 8}, 0xffffffffu, BlendMode::Opaque);
    const Image& img = r.target();
    check(img.at(0, 0) == 0xffff0000u && img.at(3, 3) == 0xffff0000u && img.at(4, 0) == 0xff00ff00u &&
              img.at(0, 4) == 0xff0000ffu && img.at(7, 7) == 0xffffffffu && img.at(8, 8) == 0xff000000u,
          "Point: 2x2 auf 8x8 gibt vier 4x4-Felder");
    // Ausschnitt: nur der rechte untere Texel.
    r.draw_sprite(t, RectI{1, 1, 1, 1}, RectF{8, 8, 4, 4}, 0xffffffffu, BlendMode::Opaque);
    check(img.at(8, 8) == 0xffffffffu && img.at(11, 11) == 0xffffffffu, "Quellrechteck wählt einen Texel");
    // Linear: zwischen rot und grün in der oberen Zeile gemischt, in den Ecken rein.
    r.begin_frame(0xff000000u);
    r.set_filter(TextureFilter::Linear);
    r.draw_sprite(t, RectI{0, 0, 2, 2}, RectF{0, 0, 8, 8}, 0xffffffffu, BlendMode::Opaque);
    const uint32_t mid = img.at(3, 0) & 0xffffffu, corner = img.at(0, 0) & 0xffffffu;
    check(corner == 0xff0000u, "Linear: Ecke unverändert");
    check(((mid >> 16) & 255) > 0x40 && ((mid >> 8) & 255) > 0x40, "Linear: Mitte mischt rot und grün");
    // Farbe moduliert: halbe Helligkeit.
    r.set_filter(TextureFilter::Point);
    r.draw_sprite(t, RectI{1, 1, 1, 1}, RectF{12, 12, 4, 4}, 0xff808080u, BlendMode::Opaque);
    check(img.at(13, 13) == 0xff808080u, "Texel mal Eckfarbe");
    // A4R4G4B4 rundet beim Anlegen.
    Image g(1, 1, 0xff123456u);
    const TextureId t4 = r.create_texture(g, TexelFormat::Argb4444);
    r.draw_sprite(t4, RectI{0, 0, 1, 1}, RectF{0, 12, 2, 2}, 0xffffffffu, BlendMode::Opaque);
    check(img.at(0, 12) == 0xff113355u, "A4R4G4B4-Textur gerundet");
    r.destroy_texture(t);
    check(!r.texture_size(t, tw, th), "Textur freigegeben");
    check(r.create_texture(Image()) == 0, "leeres Bild gibt keine Textur");
}

SACRED_TEST(gfx_soft_depth) {
    SoftRenderer r(32, 32);
    r.begin_frame(0xff000000u);
    auto quad = [&](float x, float y, float s, float z, uint32_t c, DepthMode d, BlendMode b) {
        const Vertex v[6] = {vtx(x, y, z, 0, 0, c), vtx(x + s, y, z, 0, 0, c),     vtx(x + s, y + s, z, 0, 0, c),
                             vtx(x, y, z, 0, 0, c), vtx(x + s, y + s, z, 0, 0, c), vtx(x, y + s, z, 0, 0, c)};
        r.draw_triangles(0, v, 6, b, d);
    };
    quad(0, 0, 32, 0.8f, 0xffff0000u, DepthMode::TestWrite, BlendMode::Opaque);
    quad(0, 0, 16, 0.2f, 0xff00ff00u, DepthMode::TestWrite, BlendMode::Opaque);
    quad(8, 8, 16, 0.5f, 0xff0000ffu, DepthMode::TestWrite, BlendMode::Opaque);
    const Image& img = r.target();
    check(img.at(4, 4) == 0xff00ff00u, "nah vor fern");
    check(img.at(12, 12) == 0xff00ff00u, "dahinter (0,5 hinter 0,2) verdeckt");
    check(img.at(20, 20) == 0xff0000ffu, "davor (0,5 vor 0,8) sichtbar");
    check(std::fabs(r.depth()[20 * 32 + 20] - 0.5f) < 1e-5f, "Z-Puffer geschrieben");
    quad(0, 0, 32, 0.1f, 0x80ffffffu, DepthMode::Test, BlendMode::Alpha);
    check(std::fabs(r.depth()[20 * 32 + 20] - 0.5f) < 1e-5f, "DepthMode::Test schreibt nicht");
    quad(0, 0, 32, 0.95f, 0xffffff00u, DepthMode::TestWrite, BlendMode::Opaque);
    check(img.at(30, 30) != 0xffffff00u, "ganz hinten überall verdeckt");
    r.begin_frame(0xff000000u);
    check(r.depth()[0] == 1.0f && img.at(0, 0) == 0xff000000u, "begin_frame löscht Farbe und Z");
}

SACRED_TEST(gfx_soft_present_image) {
    SoftRenderer r(16, 9);
    Image img(4, 3);
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 4; ++x) img.at(x, y) = 0x00000000u | uint32_t(y * 4 + x + 1);
    r.begin_frame(0xff000000u);
    r.present_image(img);
    const Image& t = r.target();
    check(t.at(0, 0) == 0xff000000u && t.at(1, 8) == 0xff000000u && t.at(15, 4) == 0xff000000u,
          "4:3 in 16:9: Ränder links/rechts schwarz");
    check(t.at(2, 0) == 0xff000001u && t.at(13, 8) == 0xff00000cu, "Bild 12x9 ab x=2, Alpha auf 255");
    Image same(16, 9, 0x00abcdefu);
    r.present_image(same);
    check(t.at(0, 0) == 0xffabcdefu && t.at(15, 8) == 0xffabcdefu, "gleich groß: Pixel für Pixel");
    Image cap;
    r.end_frame(&cap);
    check(cap.width == 16 && cap.height == 9 && cap.pixels == t.pixels, "Auslesen liefert den Bildspeicher");
}

// Wiederholte Texturkoordinaten (Modelle): v -1..0 zeigt dasselbe Bild wie 0..1, ohne Wiederholen die Randzeile.
static Image draw_below_zero(Renderer& r, bool wrap) {
    const TextureId t = r.create_texture(quad_colors());
    Image cap;
    r.begin_frame(0xff202020u);
    r.set_filter(TextureFilter::Point);
    r.set_wrap(wrap);
    const Vertex v[6] = {{0, 0, 0, 0, -1, 0xffffffffu},  {64, 0, 0, 1, -1, 0xffffffffu}, {0, 64, 0, 0, 0, 0xffffffffu},
                         {64, 0, 0, 1, -1, 0xffffffffu}, {64, 64, 0, 1, 0, 0xffffffffu}, {0, 64, 0, 0, 0, 0xffffffffu}};
    r.draw_triangles(t, v, 6, BlendMode::Opaque, DepthMode::Off);
    r.end_frame(&cap);
    r.destroy_texture(t);
    return cap;
}

SACRED_TEST(gfx_soft_wrap) {
    SoftRenderer r(64, 64);
    const Image src = quad_colors();
    const Image wrapped = draw_below_zero(r, true), clamped = draw_below_zero(r, false);
    check(wrapped.at(16, 16) == src.at(0, 0) && wrapped.at(16, 48) == src.at(0, 1), "wiederholt: beide Zeilen");
    check(clamped.at(16, 16) == src.at(0, 0) && clamped.at(16, 48) == src.at(0, 0), "festgehalten: nur die Randzeile");
}

SACRED_TEST(gfx_d3d9_readback) {
    if (!hardware_renderer_available()) {
        check(true, "Direct3D 9 fehlt: Test übersprungen");
        return;
    }
    Window window("sacred_test gfx", 160, 120, false);
    DisplaySettings s;
    s.width = 160;
    s.height = 120;
    s.vsync = false;
    std::string why;
    std::unique_ptr<Renderer> d3d = create_hardware_renderer(window, s, &why);
    if (!d3d) {
        check(true, "kein D3D9-Gerät (" + why + "): Test übersprungen");
        return;
    }
    check(d3d->width() == window.width() && d3d->height() == window.height(),
          "Bildspeicher so groß wie die Zeichenfläche");
    SoftRenderer soft(d3d->width(), d3d->height());
    Image cap_d3d, cap_soft;
    for (Renderer* r : {static_cast<Renderer*>(d3d.get()), static_cast<Renderer*>(&soft)}) {
        const TextureId t = r->create_texture(quad_colors());
        const TextureId t4 = r->create_texture(quad_colors(), TexelFormat::Argb4444);
        check(r->begin_frame(0xff202020u), std::string(r->name()) + ": begin_frame");
        draw_reference_scene(*r, t, t4);
        r->end_frame(r == d3d.get() ? &cap_d3d : &cap_soft);
    }
    check(cap_d3d.width == cap_soft.width && cap_d3d.height == cap_soft.height, "D3D9: Bild ausgelesen");
    if (cap_d3d.width != cap_soft.width || cap_d3d.height != cap_soft.height) return;
    int off = 0, worst = 0;
    for (size_t i = 0; i < cap_d3d.pixels.size(); ++i) {
        const int d = max_channel_diff(cap_d3d.pixels[i], cap_soft.pixels[i]);
        worst = d > worst ? d : worst;
        if (d > 3) ++off;
    }
    char buf[128];
    std::snprintf(buf, sizeof(buf), "D3D9 gleich Software: %d von %zu Pixeln weichen ab (größte Abweichung %d)", off,
                  cap_d3d.pixels.size(), worst);
    // Abweichungen nur an schrägen Kanten (Rasterung der Karte mit anderer Unterpixelgenauigkeit).
    check(off * 200 < int(cap_d3d.pixels.size()), buf);
    check(max_channel_diff(cap_d3d.at(40, 30), 0xffe0a090u) <= 2, "D3D9: Alpha-Mischung");
    check(max_channel_diff(cap_d3d.at(70, 28), 0xffe0c0a0u) <= 2, "D3D9: additive Mischung");
    check(cap_d3d.at(100, 10) == 0xffff0000u && cap_d3d.at(127, 39) == 0xffffffffu, "D3D9: Sprite mit Point-Filter");
    check(cap_d3d.at(99, 59) == 0xff202020u && cap_d3d.at(100, 60) == 0xff2080ffu &&
              cap_d3d.at(139, 99) == 0xff2080ffu && cap_d3d.at(140, 100) == 0xff202020u,
          "D3D9: Clipping (Scissor)");
    const Image wd = draw_below_zero(*d3d, true), ws = draw_below_zero(soft, true);
    check(wd.at(16, 16) == ws.at(16, 16) && wd.at(16, 48) == ws.at(16, 48), "D3D9: Texturen wiederholen wie Software");
    // Geräteverlust lässt sich nicht erzwingen; Umschalten des VSync geht über Reset und muss Texturen behalten.
    DisplaySettings v = d3d->display();
    v.vsync = true;
    check(d3d->apply_display(v), "D3D9: Reset mit neuen Einstellungen");
    int tw = 0, th = 0;
    check(d3d->texture_size(1, tw, th) && tw == 2, "D3D9: Texturen überstehen Reset");
    Image again;
    d3d->begin_frame(0xff202020u);
    draw_reference_scene(*d3d, 1, 2);
    d3d->end_frame(&again);
    check(again.pixels == cap_d3d.pixels, "D3D9: nach Reset gleiches Bild");
}

#ifdef _WIN32
// Alt+Enter schaltet nur den Modus um und kommt nicht als Enter an (sonst löste es im Menü die gewählte Schaltfläche
// aus). Maus einfangen bleibt im Hintergrundmodus aus. Nachrichten gehen direkt an das unsichtbare Testfenster.
SACRED_TEST(window_alt_enter_and_capture) {
    Window window("sacred_test window", 160, 120, false);
    const LPARAM alt = LPARAM(1) << 29;
    SendMessageA(window.handle(), WM_SYSKEYDOWN, VK_RETURN, alt);
    check(window.take_fullscreen_toggle() && !window.key_down(VK_RETURN),
          "Alt+Enter: Umschalten, Enter nicht gedrückt");
    SendMessageA(window.handle(), WM_SYSKEYDOWN, VK_RETURN, alt | (LPARAM(1) << 30));
    check(!window.take_fullscreen_toggle(), "Alt+Enter gehalten: kein zweites Umschalten");
    SendMessageA(window.handle(), WM_KEYDOWN, VK_RETURN, 0);
    check(window.key_down(VK_RETURN), "Enter allein bleibt eine Taste");
    // Verglichen wird mit vorher: die Begrenzung ist systemweit, ein anderes Programm darf die Maus gerade fangen.
    RECT before = {}, after = {};
    GetClipCursor(&before);
    window.set_mouse_capture(true);
    SendMessageA(window.handle(), WM_LBUTTONDOWN, MK_LBUTTON, 0);
    SendMessageA(window.handle(), WM_LBUTTONUP, 0, 0);
    GetClipCursor(&after);
    check(!background_mode() || EqualRect(&before, &after), "Hintergrundmodus: Maus bleibt frei");
    window.set_mouse_capture(false);
}
#endif  // _WIN32: Fensternachrichten gibt es nur unter Windows
