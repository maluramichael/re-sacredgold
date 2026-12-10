#include "hud/overview_map.h"

#include <algorithm>
#include <cmath>

#include "gfx/renderer.h"
#include "hud/hud_images.h"
#include "hud/map_view.h"
#include "ui/ui.h"
#include "world/map_data.h"

namespace sacred::hud {
namespace {

const RectF kWindow{162, 120, 700, 525};
const RectF kMinimap{800, 112, 208, 156};  // unter dem Porträt des Helden
// Die Pfeile liegen auf dem Rand des um 8 verkleinerten Fensters, vom Mittelpunkt (512, 382) aus (0x6CFADC).
constexpr float kArrowX = 512, kArrowY = 382, kArrowHalfW = 342, kArrowHalfH = 254.5f;

// Rahmen aus den Stücken der Fenster (21 oben und unten, 34 an den Seiten, 55 an den Ecken).
void frame(Ui& ui, const HudImages& img, const RectF& box, Anchor a) {
    const float x = box.x, y = box.y, w = box.w, h = box.h;
    draw_piece(ui, img, 21, RectF{x, y - 6, w, 0}, a);
    draw_piece(ui, img, 21, RectF{x, y + h, w, 0}, a);
    draw_piece(ui, img, 34, RectF{x - 6, y, 0, h}, a);
    draw_piece(ui, img, 34, RectF{x + w, y, 0, h}, a);
    draw_piece(ui, img, 55, RectF{x + w - 24, y - 11, 0, 0}, a);
    draw_piece(ui, img, 55, RectF{x - 13, y - 11, 0, 0}, a, 0xffffffffu, BlendMode::Alpha, kFlipX);
    draw_piece(ui, img, 55, RectF{x + w - 24, y + h - 8, 0, 0}, a, 0xffffffffu, BlendMode::Alpha, kFlipY);
    draw_piece(ui, img, 55, RectF{x - 13, y + h - 8, 0, 0}, a, 0xffffffffu, BlendMode::Alpha, kFlipX | kFlipY);
}

}  // namespace

void draw_minimap(Ui& ui, const HudImages& img, MapTextures& tex, const MapScene& scene, bool fog_opaque) {
    if (!ui.renderer()) return;
    LensView v;
    v.rect = kMinimap;
    v.anchor = Anchor::TopRight;
    v.zoom = 0.5f;
    v.alpha = 200;
    v.fog_opaque = fog_opaque;
    mapdata::lens_pixel(scene.hero_x, scene.hero_y, v.center_x, v.center_y);
    draw_lens(ui, img, tex, scene, v);
    // Der Held: zwei kurze weiße Linien in der Mitte.
    const float mx = kMinimap.x + kMinimap.w * 0.5f, my = kMinimap.y + kMinimap.h * 0.5f;
    draw_line(ui, mx - 6, my - 3, mx + 6, my + 3, 1.5f, v.anchor, 0xffffffffu);
    draw_line(ui, mx + 6, my - 3, mx - 6, my + 3, 1.5f, v.anchor, 0xffffffffu);
    frame(ui, img, kMinimap, v.anchor);
}

int overview_alpha(int map_alpha) {
    return std::clamp(255 - map_alpha, 96, 255);
}

bool overview_arrow(double dx, double dy, float& x, float& y, int& image) {
    // Richtung wie beim Kompass: die Weltrichtung um 45 Grad gedreht, nicht auf die Schrägansicht gestaucht.
    const double ex = dx - dy, ey = dx + dy;
    if (ex == 0 && ey == 0) return false;
    if (std::abs(ex) * kArrowHalfH >= std::abs(ey) * kArrowHalfW) {  // links oder rechts
        x = ex < 0 ? kArrowX - kArrowHalfW : kArrowX + kArrowHalfW;
        y = kArrowY + float(ey / std::abs(ex)) * kArrowHalfW;
        y = std::clamp(y, kArrowY - kArrowHalfH, kArrowY + kArrowHalfH);
        image = ex < 0 ? 236 : 237;
    } else {
        y = ey < 0 ? kArrowY - kArrowHalfH : kArrowY + kArrowHalfH;
        x = kArrowX + float(ex / std::abs(ey)) * kArrowHalfH;
        x = std::clamp(x, kArrowX - kArrowHalfW, kArrowX + kArrowHalfW);
        image = ey < 0 ? 234 : 235;
    }
    return true;
}

void draw_overview_map(Ui& ui, const HudImages& img, MapTextures& tex, const MapScene& scene, int map_alpha,
                       bool fog_opaque) {
    if (!ui.renderer()) return;
    const Anchor a = Anchor::Center;
    LensView v;
    v.rect = kWindow;
    mapdata::lens_pixel(scene.hero_x, scene.hero_y, v.center_x, v.center_y);
    v.alpha = overview_alpha(map_alpha);
    v.fog_opaque = fog_opaque;
    frame(ui, img, kWindow, a);
    draw_lens(ui, img, tex, scene, v);
    // Der Held: zwei flache weiße Linien in der Mitte (gemessen am Original, maps.md).
    draw_line(ui, 501, 379, 522, 389, 1.5f, a, 0xffffffffu);
    draw_line(ui, 522, 379, 501, 389, 1.5f, a, 0xffffffffu);
    TextStyle st;
    st.face = original_font_face(3);
    st.size = float(original_font_pixels(3));
    st.color = 0xffffff80u;
    ui.text(scene.difficulty, st, 170, 124 + 18, TextAlign::Left, 1.0f, a);
    frame(ui, img, kWindow, a);
    // Kompassmarken am Rand: Hauptquest gelb, Nebenquest blau, Nadel rot (0x9E124C).
    static const uint32_t kColors[3] = {0xffffff00u, 0xff0000ffu, 0xffff0000u};
    for (size_t k = 0; k < 3; ++k) {
        const MapScene::Marker& m = scene.markers[k];
        float x = 0, y = 0;
        int image = 0;
        if (!m.shown || !overview_arrow(m.x - scene.hero_x, m.y - scene.hero_y, x, y, image)) continue;
        draw_piece(ui, img, image, RectF{std::floor(x - 6), std::floor(y - 6), 12, 12}, a, kColors[k]);
    }
}

}  // namespace sacred::hud
