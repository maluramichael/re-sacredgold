#include "hud/world_map.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "game/coords.h"
#include "game/explored_map.h"
#include "gamedata/gamedata.h"
#include "gfx/renderer.h"
#include "hud/hud.h"
#include "hud/hud_images.h"
#include "hud/hud_layout.h"
#include "hud/hud_text.h"
#include "hud/map_view.h"
#include "ui/ui.h"
#include "world/map_data.h"

namespace sacred::hud {
namespace {

// Ornament, Knöpfe und der Streifen, über dem die Ränder nicht schieben (0x6CB530), unten mittig.
const RectF kOrnamentLeft{432, 685, 80, 65}, kOrnamentRight{512, 685, 80, 65};
const RectF kPinButton{432, 685, 34, 34}, kCloseButton{558, 685, 34, 34};
const RectF kBarStrip{400, 685, 224, 65};
constexpr double kScrollSpeed = 240;  // 4 Pixel je Bild bei 60 Bildern

bool over(const UiScale& us, const RectF& r, float mx, float my) {
    return mx >= 0 && panel_contains(us, Panel::Bar, r, mx, my);
}

float virtual_width(const UiScale& us) {
    return float(us.screen_w) / us.scale;
}
float virtual_height(const UiScale& us) {
    return float(us.screen_h) / us.scale;
}

// Verlauf von Schwarz am Schirmrand nach klar 70 Pixel innen.
void edge(Ui& ui, float x0, float y0, float x1, float y1, float ix0, float iy0, float ix1, float iy1) {
    const float s = ui.scale().scale;
    Vertex c[4];
    const float xs[4] = {x0, x1, ix1, ix0}, ys[4] = {y0, y1, iy1, iy0};
    for (int i = 0; i < 4; ++i) {
        c[i].x = xs[i] * s;
        c[i].y = ys[i] * s;
        c[i].color = i < 2 ? 0xff000000u : 0x00000000u;
    }
    const Vertex t[6] = {c[0], c[1], c[2], c[0], c[2], c[3]};
    ui.renderer()->draw_triangles(0, t, 6, BlendMode::Alpha, DepthMode::Off);
}

TextStyle font(int entry, uint32_t color) {
    TextStyle s;
    s.face = original_font_face(entry);
    s.size = float(original_font_pixels(entry));
    s.color = color;
    return s;
}

}  // namespace

void WorldMapWindow::reset() {
    close();
    scroll_x_ = scroll_y_ = 0;
}

void WorldMapWindow::open(const UiScale& us, double hero_x, double hero_y) {
    open_ = true;
    travel_ = false;
    stones_.clear();
    pin_mode_ = lens_press_ = false;
    lens_ = 0;
    drag_x_ = drag_y_ = -1;
    double mx = 0, my = 0;
    mapdata::world_map_pixel(hero_x, hero_y, mx, my);
    scroll_x_ = std::floor(mx - virtual_width(us) * 0.5);
    scroll_y_ = std::floor(my - virtual_height(us) * 0.5);
    clamp(us);
}

void WorldMapWindow::open_travel(const UiScale& us, double hero_x, double hero_y, std::vector<MapStone> stones,
                                 std::string title) {
    open(us, hero_x, hero_y);
    travel_ = true;
    stones_ = std::move(stones);
    travel_title_ = std::move(title);
}

void WorldMapWindow::close() {
    open_ = pin_mode_ = lens_press_ = travel_ = false;
    stones_.clear();
    lens_ = 0;
}

int WorldMapWindow::stone_at(const UiScale& us, float mx, float my) const {
    if (!travel_ || mx < 0 || my < 0) return -1;
    for (const MapStone& st : stones_) {
        if (!st.unlocked) continue;
        float sx = 0, sy = 0;
        screen_of(us, game::cell_center_units(st.cx), game::cell_center_units(st.cy), sx, sy);
        if (std::abs(mx - sx) <= 20 * us.scale && std::abs(my - sy) <= 20 * us.scale) return st.id;
    }
    return -1;
}

void WorldMapWindow::clamp(const UiScale& us) {
    const auto hold = [](double v, double size, double screen) {
        return screen >= size ? (size - screen) * 0.5 : std::clamp(v, 0.0, size - screen);
    };
    scroll_x_ = hold(scroll_x_, mapdata::kWorldWidth, virtual_width(us));
    scroll_y_ = hold(scroll_y_, mapdata::kWorldHeight, virtual_height(us));
}

void WorldMapWindow::screen_of(const UiScale& us, double ux, double uy, float& sx, float& sy) const {
    double mx = 0, my = 0;
    mapdata::world_map_pixel(ux, uy, mx, my);
    sx = float((mx - scroll_x_) * us.scale);
    sy = float((my - scroll_y_) * us.scale);
}

bool WorldMapWindow::target(const std::string& name, const UiScale& us, float& sx, float& sy) {
    if (name != "map:close" && name != "map:pin") return false;
    panel_center(us, Panel::Bar, name == "map:close" ? kCloseButton : kPinButton, sx, sy);
    return true;
}

MapFrame WorldMapWindow::before_hud(const UiScale& us, HudInput& in, const MapInput& map, game::ExploredMap& explored,
                                    double hero_x, double hero_y, bool blocked) {
    MapFrame out;
    mouse_x_ = in.mouse_x;
    mouse_y_ = in.mouse_y;
    const bool released = was_left_ && !map.left_down;
    was_left_ = map.left_down;
    const bool bar_button_click =
        !open_ && in.left_pressed && over(us, bar_button(BarButton::Map), in.mouse_x, in.mouse_y);
    if (!open_) {
        if ((map.key_m || bar_button_click) && !blocked) {
            open(us, hero_x, hero_y);
            out.opened = true;
        } else {
            return out;
        }
    } else if (map.key_m || blocked) {
        close();
    } else if (in.key_escape) {
        close();
        out.escape_used = true;
        in.key_escape = false;
    } else if (in.left_pressed && over(us, kCloseButton, in.mouse_x, in.mouse_y)) {
        close();
        out.click_used = true;
    } else {
        clamp(us);  // die Auflösung kann sich geändert haben
        const bool known = in.mouse_x >= 0 && in.mouse_y >= 0;
        const float vx = in.mouse_x / us.scale, vy = in.mouse_y / us.scale;
        const bool on_bar = over(us, kBarStrip, in.mouse_x, in.mouse_y);
        if (in.left_pressed) {
            if (travel_ && !on_bar) out.stone = stone_at(us, in.mouse_x, in.mouse_y);
            if (out.stone >= 0)
                lens_press_ = false;
            else if (over(us, kPinButton, in.mouse_x, in.mouse_y))
                pin_mode_ = true;
            else
                lens_press_ = !pin_mode_ && !on_bar && known;
        }
        if (!map.left_down) lens_press_ = false;
        // Nadel setzen beim Loslassen; ihr Punkt ist der Zeiger.
        if (pin_mode_ && released && known && !on_bar) {
            double ux = 0, uy = 0;
            mapdata::world_map_units(vx + scroll_x_, vy + scroll_y_, ux, uy);
            explored.set_pin(ux, uy);
        }
        if (in.right_pressed && known) {
            // Rechter Druck auf der Nadel (64 x 64, Spitze 16 links über der Mitte) nimmt sie weg, sonst endet der
            // Nadelmodus.
            float px = 0, py = 0;
            if (explored.has_pin()) screen_of(us, explored.pin_x(), explored.pin_y(), px, py);
            if (explored.has_pin() && std::abs(in.mouse_x - px - 16 * us.scale) <= 32 * us.scale &&
                std::abs(in.mouse_y - py - 16 * us.scale) <= 32 * us.scale)
                explored.clear_pin();
            else
                pin_mode_ = false;
        }
        // Schieben: die rechte Taste zieht die Karte, sonst schiebt der Zeiger am Rand (nicht im Nadelmodus).
        if (map.right_down && known) {
            if (drag_x_ >= 0) {
                scroll_x_ -= (in.mouse_x - drag_x_) / us.scale;
                scroll_y_ -= (in.mouse_y - drag_y_) / us.scale;
            }
            drag_x_ = in.mouse_x;
            drag_y_ = in.mouse_y;
        } else {
            drag_x_ = drag_y_ = -1;
        }
        if (known && !pin_mode_ && !map.left_down && !map.right_down && !on_bar) {
            const double step = kScrollSpeed * in.dt;
            if (pointer_pixel(in.mouse_x) < us.scale) scroll_x_ -= step;
            if (pointer_pixel(in.mouse_x) >= float(us.screen_w) - 2 * us.scale) scroll_x_ += step;
            if (pointer_pixel(in.mouse_y) < us.scale) scroll_y_ -= step;
            if (pointer_pixel(in.mouse_y) >= float(us.screen_h) - 2 * us.scale) scroll_y_ += step;
        }
        clamp(us);
        // Die Lupe blendet mit 5 je Sekunde ein und aus.
        lens_ = std::clamp(lens_ + float(in.dt) * (lens_press_ ? 5.0f : -5.0f), 0.0f, 1.0f);
    }
    // Die Karte nimmt alles: die Oberfläche darunter sieht keine Maus und keine Buchstaben.
    out.over_ui = true;
    out.click_used = out.click_used || in.left_pressed || in.right_pressed;
    in.left_pressed = in.right_pressed = false;
    in.key_inventory = in.key_character = in.key_potion = in.key_collect = in.key_book = false;
    in.mouse_x = in.mouse_y = -1;
    return out;
}

void WorldMapWindow::draw(Ui& ui, const HudImages& img, MapTextures& tex, const MapScene& scene,
                          const GameData& gd) const {
    Renderer* r = ui.renderer();
    if (!r || !open_ || !scene.explored) return;
    const UiScale& us = ui.scale();
    const float s = us.scale, w = virtual_width(us), h = virtual_height(us);
    const Anchor a = Anchor::TopLeft;
    r->set_filter(TextureFilter::Linear);
    r->fill_rect(RectF{0, 0, float(us.screen_w), float(us.screen_h)}, 0xff000000u);
    // 1. Die 88 Bilder, in ganzen Bildschirmpixeln aneinander.
    const auto sx = [&](double mx) { return float(std::floor((mx - scroll_x_) * s + 0.5)); };
    const auto sy = [&](double my) { return float(std::floor((my - scroll_y_) * s + 0.5)); };
    for (int row = 0; row < mapdata::kWorldRows; ++row)
        for (int col = 0; col < mapdata::kWorldCols; ++col) {
            const double x = col * mapdata::kTile, y = row * mapdata::kTile;
            const RectF dst{sx(x), sy(y), sx(x + mapdata::kTile) - sx(x), sy(y + mapdata::kTile) - sy(y)};
            if (dst.x >= float(us.screen_w) || dst.y >= float(us.screen_h) || dst.x + dst.w <= 0 || dst.y + dst.h <= 0)
                continue;
            const TextureId t = tex.get(*r, mapdata::world_tile_name(row, col));
            if (t) r->draw_sprite(t, RectI{0, 0, mapdata::kTile, mapdata::kTile}, dst);
        }
    // Punkt der Karte in virtuellen Pixeln des Schirms.
    const auto at = [&](double ux, double uy, float& x, float& y) {
        double mx = 0, my = 0;
        mapdata::world_map_pixel(ux, uy, mx, my);
        x = float(mx - scroll_x_);
        y = float(my - scroll_y_);
    };
    const auto at_cell = [&](int cx, int cy, float& x, float& y) {
        at(game::cell_center_units(cx), game::cell_center_units(cy), x, y);
    };
    // 2. Ortsnamen gesehener Sektoren (das Original schreibt sie auf einem Bogen; hier gerade).
    for (const MapName& n : scene.names) {
        if (!scene.explored->seen(n.cx >> 6, n.cy >> 6)) continue;
        float x = 0, y = 0;
        at_cell(n.cx, n.cy, x, y);
        ui.text(n.text, font(3, 0xd0100800u), x, y + 6, TextAlign::Center, 1.0f, a);
    }
    // 3. Teleporter betretener Sektoren; in der Reise-Karte statt dessen die Steine zur Wahl.
    size_t portals = 0;
    const mapdata::CellPoint* p = mapdata::portals(&portals);
    for (size_t i = 0; i < portals && !travel_; ++i) {
        if (!scene.explored->entered(p[i].x >> 6, p[i].y >> 6)) continue;
        float x = 0, y = 0;
        at_cell(p[i].x, p[i].y, x, y);
        draw_piece(ui, img, 125, RectF{x - 16, y - 16, 32, 32}, a);
    }
    const float tvx = mouse_x_ / s, tvy = mouse_y_ / s;
    for (const MapStone& st : stones_) {
        float x = 0, y = 0;
        at_cell(st.cx, st.cy, x, y);
        if (!st.unlocked) {  // noch nicht betreten: blass, ohne Namen
            draw_piece(ui, img, 125, RectF{x - 12, y - 12, 24, 24}, a, 0x60ffffffu);
            continue;
        }
        const bool hot = mouse_x_ >= 0 && std::abs(tvx - x) <= 20 && std::abs(tvy - y) <= 20;
        const float side = hot ? 48.0f : 40.0f;
        draw_piece(ui, img, 125, RectF{x - side * 0.5f, y - side * 0.5f, side, side}, a,
                   hot ? 0xffffff80u : 0xffffffffu);
        TextStyle label = font(2, hot ? 0xffffff80u : 0xffffffffu);
        label.outline = 0xff000000u;
        ui.text(st.label, label, x, y + 36, TextAlign::Center, 1.0f, a);
    }
    // 4. Grenze des betretenen Lands: rote Punkte an nicht betretenen Sektoren zu jedem betretenen Nachbarn.
    static const struct {
        int dx, dy, px, py;
    } kNear[8] = {{-1, -1, 0, -20}, {0, -1, 10, -10}, {1, -1, 20, 0},  {-1, 0, -10, -10},
                  {1, 0, 10, 10},   {-1, 1, -20, 0},  {0, 1, -10, 10}, {1, 1, 0, 20}};
    for (const auto& [key, sector] : scene.explored->sectors()) {
        if (!sector.entered) continue;
        for (const auto& n : kNear) {
            const int ox = key % 100 - n.dx, oy = key / 100 - n.dy;  // der Sektor, für den dieser der Nachbar ist
            if (ox < 0 || oy < 0 || ox >= 100 || oy >= 100 || scene.explored->entered(ox, oy)) continue;
            float x = 0, y = 0;
            at(ox * 64 * mapdata::kUnits, oy * 64 * mapdata::kUnits, x, y);
            fill_rect(ui, RectF{x + float(n.px) - 1, y + 20 + float(n.py) - 1, 2, 2}, a, 0xffff0000u);
        }
    }
    // 5. Der Held: weißes Kreuz, die Diagonalen eines Quadrats von 22 Pixeln.
    {
        float x = 0, y = 0;
        at(scene.hero_x, scene.hero_y, x, y);
        draw_line(ui, x - 11, y - 11, x + 11, y + 11, 1.5f, a, 0xffffffffu);
        draw_line(ui, x - 11, y + 11, x + 11, y - 11, 1.5f, a, 0xffffffffu);
    }
    // 6. Nadel.
    if (scene.markers[2].shown) {
        float x = 0, y = 0;
        at(scene.markers[2].x, scene.markers[2].y, x, y);
        const float xs[4] = {x - 16, x + 48, x + 48, x - 16}, ys[4] = {y - 16, y - 16, y + 48, y + 48};
        draw_texture_quad(ui, tex.get(*r, "MOUSE_PUSHPIN.TGA"), xs, ys, a);
    }
    // 7. Quests an der Zelle ihres Kompasses; die Titel unter dem Zeiger als Hinweis.
    const float mvx = mouse_x_ / s, mvy = mouse_y_ / s;
    std::vector<std::string> titles;
    for (const MapQuest& q : scene.quests) {
        float x = 0, y = 0;
        at_cell(q.cx, q.cy, x, y);
        const float side = q.main ? 14.0f : 8.0f;
        draw_piece(ui, img, q.main ? 138 : 139, RectF{x - side * 0.5f, y - side * 0.5f, side, side}, a,
                   map_quest_color(q));
        if (mouse_x_ >= 0 && std::abs(mvx - x) <= 8 && std::abs(mvy - y) <= 8 && !q.title.empty())
            titles.push_back(q.title);
    }
    // 8. Lupe um den Punkt unter dem Zeiger.
    if (lens_ > 0 && mouse_x_ >= 0) {
        double ux = 0, uy = 0;
        mapdata::world_map_units(mvx + scroll_x_, mvy + scroll_y_, ux, uy);
        LensView v;
        v.rect = RectF{512 - 350 * lens_, 384 - 262.5f * lens_, 700 * lens_, 525 * lens_};
        mapdata::lens_pixel(ux, uy, v.center_x, v.center_y);
        v.opacity = lens_;
        draw_lens(ui, img, tex, scene, v);
        titles.clear();
    }
    // 9. Schwarzer Rand, Rahmen (Bilder 310 bis 321 um (48, 48), 0x725870), Ornament und Knöpfe.
    edge(ui, 0, 0, w, 0, 70, 70, w - 70, 70);
    edge(ui, w, 0, w, h, w - 70, 70, w - 70, h - 70);
    edge(ui, w, h, 0, h, w - 70, h - 70, 70, h - 70);
    edge(ui, 0, h, 0, 0, 70, h - 70, 70, 70);
    const float x0 = 48, y0 = 48, fw = w - 96, fh = h - 96;
    // In anderen Seitenverhältnissen geht die Länge nicht auf: das letzte Stück jeder Kante wird gekürzt.
    for (int i = 0; 32.0f * float(i) < fw - 0.5f; ++i) {
        const float x = x0 + 32.0f * float(i), part = std::min(32.0f, x0 + fw - x);
        draw_piece(ui, img, 311, RectF{x, y0 - 44, part, 0}, a);
        draw_piece(ui, img, 313, RectF{x, y0 + fh + 12, part, 0}, a);
    }
    for (int i = 0; 32.0f * float(i) < fh - 0.5f; ++i) {
        const float y = y0 + 32.0f * float(i), part = std::min(32.0f, y0 + fh - y);
        draw_piece(ui, img, 310, RectF{x0 - 41, y, 0, part}, a);
        draw_piece(ui, img, 312, RectF{x0 + fw + 15, y, 0, part}, a);
    }
    draw_piece(ui, img, 318, RectF{x0 - 41, y0 - 44, 0, 0}, a);
    draw_piece(ui, img, 319, RectF{x0 + fw, y0 - 44, 0, 0}, a);
    draw_piece(ui, img, 320, RectF{x0 - 41, y0 + fh, 0, 0}, a);
    draw_piece(ui, img, 321, RectF{x0 + fw, y0 + fh, 0, 0}, a);
    draw_piece(ui, img, 228, kOrnamentLeft, Anchor::Bottom);
    draw_piece(ui, img, 229, kOrnamentRight, Anchor::Bottom);
    draw_piece(ui, img, pin_mode_ ? 231 : 230, kPinButton, Anchor::Bottom);
    draw_piece(ui, img, 232, kCloseButton, Anchor::Bottom);
    if (travel_ && !travel_title_.empty()) {
        TextStyle head = font(1, 0xffffff80u);
        head.outline = 0xff000000u;
        ui.text(travel_title_, head, w * 0.5f, 34, TextAlign::Center, 1.0f, a);
    }
    if (!titles.empty()) {
        const TextStyle st = font(2, 0xffffffffu);
        float tw = 0;
        for (const std::string& t : titles) tw = std::max(tw, ui.text_width(t, st));
        const float th = 18.0f * float(titles.size()) + 4;
        float x = mvx + 34;
        if (x + tw + 4 > w) x = mvx - 34 - tw;
        fill_rect(ui, RectF{x - 2, mvy, tw + 4, th}, a, 0x7f7f7f7fu);
        for (size_t i = 0; i < titles.size(); ++i)
            ui.text(titles[i], st, x, mvy + 15 + 18.0f * float(i), TextAlign::Left, 1.0f, a);
    }
    for (int k = 0; k < 2; ++k) {
        const RectF& b = k == 0 ? kPinButton : kCloseButton;
        if (!over(us, b, mouse_x_, mouse_y_)) continue;
        const std::string text = gd.texts.text_by_name(k == 0 ? "UI_TOOLTIP_MAP1" : "UI_TOOLTIP_MAP2");
        draw_tip_box(ui, img, {TipLine{text, 0xffffffffu}}, b.x + b.w * 0.5f, b.y - 20, Anchor::Bottom, true);
    }
}

bool WorldMapWindow::draw_cursor(Ui& ui, MapTextures& tex, float mouse_x, float mouse_y) const {
    if (!open_ || !pin_mode_ || !ui.renderer() || mouse_x < 0 || mouse_y < 0) return false;
    const float s = ui.scale().scale;
    const float x = pointer_pixel(mouse_x) / s - 16, y = pointer_pixel(mouse_y) / s - 16;
    const float xs[4] = {x, x + 64, x + 64, x}, ys[4] = {y, y, y + 64, y + 64};
    const TextureId t = tex.get(*ui.renderer(), "MOUSE_PUSHPIN.TGA");
    draw_texture_quad(ui, t, xs, ys, Anchor::TopLeft);
    return t != 0;
}

}  // namespace sacred::hud
