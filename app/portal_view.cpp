#include "portal_view.h"

#include <cmath>
#include <string>

#include "gfx/renderer.h"
#include "ui/widgets.h"

namespace sacred {

namespace {

constexpr uint32_t kRowColor = 0xFFFFFFFFu;
constexpr uint32_t kRowHover = 0xFFFFFF80u;
constexpr uint32_t kRowLocked = 0xFF3F3F3Fu;
constexpr float kWidth = 360.0f, kLine = 25.0f;
// Tor in Weltpixeln: Breite, Höhe, Abstand der Mitte über dem Standpunkt.
constexpr double kGateW = 114.0, kGateH = 198.0, kGateLift = 95.0;

bool contains(const RectF& r, float x, float y) {
    return r.w > 0 && x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

}  // namespace

bool PortalView::over(const interact::Interaction& in, float mx, float my) const {
    return in.portal_menu().open && contains(window_, mx, my);
}

uint32_t PortalView::pick_gate(float mx, float my) const {
    for (const Gate& g : gates_)
        if (contains(g.box, mx, my)) return g.id;
    return 0;
}

void PortalView::draw_gates(Ui& ui, game::GameSession& s, const game::View& view) {
    gates_.clear();
    Renderer* r = ui.renderer();
    const int floor = s.game().hero().floor;
    for (const game::WorldObject& o : s.population().objects()) {
        if (o.gone || !interact::is_gate_type(o.type) || o.floor != floor) continue;
        const double ux = game::cell_center_units(o.cx), uy = game::cell_center_units(o.cy);
        const double sx = view.screen_x(game::units_to_px_x(ux, uy));
        // Erst der Abstand zum Bild, dann die Höhe: sie lädt den Sektor.
        if (sx < -kGateW * view.zoom || sx > view.width + kGateW * view.zoom) continue;
        const double flat = view.screen_y(game::units_to_px_y(ux, uy));
        if (flat < -2 * kGateH * view.zoom || flat > view.height + 2 * kGateH * view.zoom) continue;
        const double lift = s.terrain().stand_height(ux, uy, o.floor) * game::kModelPixels * game::kViewCos;
        const double sy = view.screen_y(game::units_to_px_y(ux, uy) - lift);
        const double w = kGateW * view.zoom, h = kGateH * view.zoom, mid = sy - kGateLift * view.zoom;
        gates_.push_back(Gate{o.id, RectF{float(sx - w * 0.5), float(mid - h * 0.5), float(w), float(h)}});
        if (!r) continue;
        // Oval aus Streifen, außen violett und innen blau.
        constexpr int kStrips = 33;
        for (int i = 0; i < kStrips; ++i) {
            const double t = (i + 0.5) / kStrips * 2.0 - 1.0, half = w * 0.5 * std::sqrt(1.0 - t * t);
            const float y = float(mid - h * 0.5 + h * i / kStrips), sh = float(h / kStrips + 1.0);
            r->fill_rect(RectF{float(sx - half), y, float(2 * half), sh}, 0x308040FFu, BlendMode::Additive);
            r->fill_rect(RectF{float(sx - half * 0.6), y, float(1.2 * half), sh}, 0x302080FFu, BlendMode::Additive);
        }
    }
}

void PortalView::draw_list(Ui& ui, interact::Interaction& in, const UiInput& input) {
    window_ = RectF{};
    const interact::PortalMenu& m = in.portal_menu();
    if (!m.open || map_mode_) return;
    const std::vector<const interact::Portal*> rows = interact::portal_list(m.underworld);
    TextStyle st = style_font3();
    const float h = kLine * float(rows.size() + 2) + 24.0f;
    const RectF box{512.0f - kWidth * 0.5f, 384.0f - h * 0.5f, kWidth, h};
    window_ = ui.screen(box);
    ui.fill(box, 0xCF000000u);
    ui.piece(21, box.x + 4, box.y - 4, box.w - 4, 6);
    ui.piece(21, box.x + 4, box.y + box.h - 3, box.w - 4, 6);
    ui.piece(34, box.x - 4, box.y, 6, box.h);
    ui.piece(34, box.x + box.w, box.y, 6, box.h);
    float y = box.y + 12.0f;
    st.color = kRowHover;
    ui.text(in.display_text("UI_PORTAL_TITLE"), st, 512.0f, y + st.size, TextAlign::Center);
    y += kLine;
    int chosen = -1;
    bool close = false;
    for (const interact::Portal* p : rows) {
        const RectF line{box.x + 8.0f, y, box.w - 16.0f, kLine};
        const bool unlocked = in.teleporters().count(p->id) != 0;
        const bool hover = unlocked && ui.hover(line);
        st.color = !unlocked ? kRowLocked : hover ? kRowHover : kRowColor;
        ui.text(in.display_text(p->label), st, 512.0f, y + st.size, TextAlign::Center);
        if (hover && input.mouse_pressed) chosen = p->id;
        y += kLine;
    }
    const RectF line{box.x + 8.0f, y, box.w - 16.0f, kLine};
    const bool hover = ui.hover(line);
    st.color = hover ? 0xFFFFFF00u : 0xFF00FF00u;  // wie die Knöpfe der Dialogfenster
    ui.text(in.display_text("UI_CANCEL"), st, 512.0f, y + st.size, TextAlign::Center);
    close = hover && input.mouse_pressed;
    if (chosen >= 0)
        in.use_portal(chosen);
    else if (close)
        in.close_portals();
}

void PortalView::frame(Ui& ui, interact::Interaction& in, game::GameSession& s, const game::View& view,
                       const UiInput& input) {
    draw_gates(ui, s, view);
    draw_list(ui, in, input);
}

}  // namespace sacred
