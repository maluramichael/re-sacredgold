#include "hud/map_view.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "assets/texture.h"
#include "core/image.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "gfx/renderer.h"
#include "hud/hud_images.h"
#include "interact/interaction.h"
#include "ui/ui.h"
#include "world/map_data.h"

namespace sacred::hud {
namespace {

constexpr size_t kPictureLimit = 160;  // Bilder zu 256 x 256 (ARGB4444 je 128 KB)

// Sicht des Helden, in der Kreaturen auch auf Unaufgedecktem zu sehen sind (Welteinheiten je Achse, maps.md).
constexpr double kSightDay = 650, kSightDungeon = 300, kSightNight = 350;

// Vier Ecken (oben links, oben rechts, unten rechts, unten links) in virtuellen Pixeln, Textur 0: einfarbig.
void quad(Ui& ui, TextureId tex, const float (&x)[4], const float (&y)[4], Anchor a, uint32_t color) {
    if (!ui.renderer()) return;
    const float u[4] = {0, 1, 1, 0}, v[4] = {0, 0, 1, 1};
    Vertex c[4];
    for (int i = 0; i < 4; ++i) {
        const RectF p = ui.scale().place(RectF{x[i], y[i], 0, 0}, a);
        c[i].x = p.x;
        c[i].y = p.y;
        c[i].u = u[i];
        c[i].v = v[i];
        c[i].color = color;
    }
    const Vertex t[6] = {c[0], c[1], c[2], c[0], c[2], c[3]};
    ui.renderer()->draw_triangles(tex, t, 6, BlendMode::Alpha, DepthMode::Off);
}

void square(Ui& ui, TextureId tex, float x, float y, float w, float h, Anchor a, uint32_t color) {
    const float xs[4] = {x, x + w, x + w, x}, ys[4] = {y, y, y + h, y + h};
    quad(ui, tex, xs, ys, a, color);
}

uint32_t with_alpha(uint32_t color, float alpha) {
    const float a = float(color >> 24) * alpha;
    return (uint32_t(std::clamp(a, 0.0f, 255.0f)) << 24) | (color & 0xffffffu);
}

bool goal_units(const game::GameSession& s, const interact::QuestRecord& q, double& x, double& y) {
    if (q.goal.cell) {
        x = game::cell_center_units(q.goal.x);
        y = game::cell_center_units(q.goal.y);
        return true;
    }
    if (q.goal.object.empty()) return false;
    // Population::find_* ist nur ein Nachsehen, aber nicht const.
    game::Population& pop = const_cast<game::GameSession&>(s).population();
    if (const game::Creature* c = pop.find_creature(q.goal.object)) {
        x = c->x;
        y = c->y;
        return true;
    }
    if (const game::WorldObject* o = pop.find_object(q.goal.object)) {
        x = o->x;
        y = o->y;
        return true;
    }
    return false;
}

void collect_dots(const game::GameSession& s, double day_minutes, MapScene& out) {
    const game::Hero& h = s.game().hero();
    const game::SectorData* sector = const_cast<game::GameSession&>(s).store().peek(h.cell_x() >> 6, h.cell_y() >> 6);
    const int minute = int(day_minutes) % 1440;
    const double base =
        sector && sector->ls.sector.dungeon ? kSightDungeon : (minute < 200 || minute > 1340 ? kSightNight : kSightDay);
    const double sight = base + (s.has_character() ? 8 * s.character().block().effects.sight : 0);
    for (const game::Creature& c : s.population().creatures()) {
        if (c.gone) continue;
        if (c.type >= 163 && c.type <= 166) continue;  // Krebse und Fische
        const CreatureRecord* rec = c.type >= 0 ? s.data().creatures.find(uint32_t(c.type)) : nullptr;
        MapDot d;
        d.x = c.x;
        d.y = c.y;
        const bool merchant = (c.services & (game::kServiceSmith | game::kServiceTrader | game::kServiceMaster)) != 0;
        if (c.follows())
            d.color = 0xffbfb400u;
        else if (c.dead)
            d.color = 0xffa0a0a0u;
        else if (!c.dialog_name.empty())
            d.color = 0xffffffffu;
        else if (c.hostile)
            d.color = 0xffff0000u;
        else if (merchant)
            d.color = 0xffffff00u;
        else if (rec && rec->creature_class == 6)  // Tiere erscheinen nicht
            continue;
        else
            d.color = 0xff0000ffu;
        if (merchant && !c.dead)
            d.picture = (c.services & game::kServiceSmith)    ? "MOUSE_BLACKSMITH.TGA"
                        : (c.services & game::kServiceMaster) ? "MOUSE_COMBO.TGA"
                                                              : "MOUSE_TRADER.TGA";
        const bool near = std::abs(c.x - h.x) <= sight && std::abs(c.y - h.y) <= sight;
        // Weiter weg nur auf Aufgedecktem und nicht, wer feindlich ist.
        if (!near && !(s.explored().explored(c.cell_x(), c.cell_y()) && d.color != 0xffff0000u)) continue;
        out.dots.push_back(d);
    }
    MapDot hero;
    hero.x = h.x;
    hero.y = h.y;
    hero.color = 0xffffe400u;
    out.dots.push_back(hero);
}

}  // namespace

uint32_t map_quest_color(const MapQuest& q) {
    if (q.state == MapQuestState::Finished) return 0xff00ff00u;
    if (q.state == MapQuestState::Lost) return 0xffff0000u;
    return q.main ? 0xffffff80u : 0xff006cffu;
}

MapScene collect_map_scene(const game::GameSession& s, const interact::Interaction* in, double day_minutes,
                           bool with_dots) {
    MapScene out;
    out.explored = &s.explored();
    const game::Hero& h = s.game().hero();
    out.hero_x = h.x;
    out.hero_y = h.y;
    static const char* const kDifficulty[] = {"UI_DIFFICULTY_BRONZE", "UI_DIFFICULTY_SILVER", "UI_DIFFICULTY_GOLD",
                                              "UI_DIFFICULTY_PLATINUM", "UI_DIFFICULTY_NIOB"};
    const int difficulty = std::clamp(s.config().hero.difficulty, 0, 4);
    out.difficulty = s.data().texts.text_by_name(kDifficulty[difficulty]);
    if (s.explored().has_pin()) out.markers[2] = {true, s.explored().pin_x(), s.explored().pin_y()};
    // SetMapIcon (97): mit Text ein Ortsname, ohne ein Zeichen der Art im niedrigen Byte der dritten Zahl.
    for (const game::MapIcon& m : s.host().item_scripts().map_icons) {
        if (!m.text.empty())
            out.names.push_back({m.x, m.y, in ? in->display_text(m.text) : m.text});
        else if ((m.a & 0xff) >= 1 && (m.a & 0xff) <= 4)
            out.places.push_back({m.x, m.y, m.a & 0xff});
    }
    if (in) {
        const interact::QuestRecord* newest[2] = {nullptr, nullptr};  // Haupt-, Nebenquest
        for (const interact::QuestRecord* q : in->journal().accepted()) {
            if (q->main_quest())
                newest[0] = q;
            else if (q->id >= 100 && !(q->id >= 9000 && q->id < 9500))
                newest[1] = q;
            double x = 0, y = 0;
            if (!goal_units(s, *q, x, y)) continue;
            MapQuest m;
            m.id = q->id;
            m.cx = game::unit_to_cell(x);
            m.cy = game::unit_to_cell(y);
            m.main = q->main_quest();
            m.state =
                q->state == interact::QuestState::Open
                    ? MapQuestState::Open
                    : (q->state == interact::QuestState::Finished ? MapQuestState::Finished : MapQuestState::Lost);
            if (!q->title_key.empty()) m.title = in->display_text(q->title_key);
            out.quests.push_back(std::move(m));
        }
        for (int k = 0; k < 2; ++k) {
            double x = 0, y = 0;
            if (newest[k] && newest[k]->state == interact::QuestState::Open && goal_units(s, *newest[k], x, y))
                out.markers[size_t(k)] = {true, x, y};
        }
    }
    if (with_dots) collect_dots(s, day_minutes, out);
    return out;
}

TextureId MapTextures::get(Renderer& r, const std::string& name) {
    Entry& e = pictures_[name];
    if (e.used == 0) {
        const int i = archive_ ? archive_->find(name) : -1;
        if (i >= 0) {
            const Image img = archive_->decode(uint32_t(i));
            if (!img.empty()) e.id = r.create_texture(img, TexelFormat::Argb4444);
        }
    }
    e.used = frame_ + 1;
    const TextureId id = e.id;
    while (pictures_.size() > kPictureLimit) {
        auto oldest = pictures_.begin();
        for (auto it = std::next(pictures_.begin()); it != pictures_.end(); ++it)
            if (it->second.used < oldest->second.used) oldest = it;
        if (oldest->second.used >= frame_ + 1) break;  // alle in diesem Bild gebraucht
        if (oldest->second.id) r.destroy_texture(oldest->second.id);
        pictures_.erase(oldest);
    }
    return id;
}

TextureId MapTextures::fog(Renderer& r, const game::ExploredMap& map, int sx, int sy, bool opaque) {
    const game::ExploredMap::Sector* s = map.sector(sx, sy);
    if (!s || std::all_of(s->bits.begin(), s->bits.end(), [](uint8_t b) { return b == 0; })) return 0;
    Fog& f = fogs_[sy * 100 + sx];
    if (f.id && f.bits == s->bits && f.opaque == opaque) return f.id;
    f.bits = s->bits;
    f.opaque = opaque;
    Image img(32, 32);
    const uint32_t dark = opaque ? 0xff000000u : 0x88000000u;  // halb: 4-Bit-Alpha 8 von 15
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) img.at(x, y) = (s->bits[size_t(y * 4 + x / 8)] >> (x & 7)) & 1 ? 0u : dark;
    if (f.id)
        r.update_texture(f.id, img);
    else
        f.id = r.create_texture(img);
    return f.id;
}

void MapTextures::release(Renderer& r) {
    for (auto& [name, e] : pictures_)
        if (e.id) r.destroy_texture(e.id);
    for (auto& [key, f] : fogs_)
        if (f.id) r.destroy_texture(f.id);
    pictures_.clear();
    fogs_.clear();
}

void draw_line(Ui& ui, float x0, float y0, float x1, float y1, float w, Anchor a, uint32_t color) {
    const float dx = x1 - x0, dy = y1 - y0;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len <= 0) return;
    const float nx = -dy / len * w * 0.5f, ny = dx / len * w * 0.5f;
    const float x[4] = {x0 + nx, x1 + nx, x1 - nx, x0 - nx}, y[4] = {y0 + ny, y1 + ny, y1 - ny, y0 - ny};
    quad(ui, 0, x, y, a, color);
}

void draw_lens(Ui& ui, const HudImages& img, MapTextures& tex, const MapScene& scene, const LensView& view) {
    Renderer* r = ui.renderer();
    if (!r || !scene.explored || view.rect.w <= 0 || view.rect.h <= 0) return;
    const Anchor a = view.anchor;
    const RectF sr = ui.scale().place(view.rect, a);
    const RectI clip{int(std::floor(sr.x)), int(std::floor(sr.y)), int(std::ceil(sr.w)), int(std::ceil(sr.h))};
    r->set_clip(&clip);
    r->set_filter(TextureFilter::Linear);
    const double mid_x = view.rect.x + view.rect.w * 0.5, mid_y = view.rect.y + view.rect.h * 0.5;
    const double seen_w = view.rect.w / view.zoom, seen_h = view.rect.h / view.zoom;  // in Pixeln der Karte
    const double left = view.center_x - seen_w * 0.5, right = view.center_x + seen_w * 0.5;
    const double top = view.center_y - seen_h * 0.5, bottom = view.center_y + seen_h * 0.5;
    const auto sx_of = [&](double lx) { return float((lx - view.center_x) * view.zoom + mid_x); };
    const auto sy_of = [&](double ly) { return float((ly - view.center_y) * view.zoom + mid_y); };
    const uint32_t ground = with_alpha((uint32_t(view.alpha) << 24) | 0xffffffu, view.opacity);
    // Sektor unter der Mitte: Schrägebene zurück (x - y) = cx / 256, (x + y) = cy / 128.
    const int mx = int(std::floor((view.center_x / 256.0 + view.center_y / 128.0) * 0.5));
    const int my = int(std::floor((view.center_y / 128.0 - view.center_x / 256.0) * 0.5));
    const int reach = int(seen_w / 256 + seen_h / 128) + 3;
    // Boden: eine Spalte nach der anderen von links, jede von oben (die Bilder liegen lückenlos wie Ziegel).
    for (int d = -2 * reach; d <= 2 * reach; ++d)
        for (int sum = -2 * reach; sum <= 2 * reach; ++sum) {
            if (((d + sum) & 1) != 0) continue;
            const int sx = mx + (sum + d) / 2, sy = my + (sum - d) / 2;
            double px = 0, py = 0;
            mapdata::sector_picture_corner(sx, sy, px, py);
            if (px >= right || px + 256 <= left || py >= bottom || py + 256 <= top) continue;
            const bool exists = sx >= 0 && sy >= 0 && sx < 100 && sy < 100;
            const TextureId t = exists ? tex.get(*r, mapdata::minimap_name(sx, sy)) : 0;
            const float side = 256 * view.zoom;
            square(ui, t, sx_of(px), sy_of(py), side, side, a, t ? ground : ground & 0xff000000u);
        }
    // Kriegsnebel: je Sektor seine Raute, die Textur mit u entlang x und v entlang y der Zellen.
    const uint32_t full = with_alpha(view.fog_opaque ? 0xff000000u : 0x88000000u, view.opacity);
    for (int dx = -reach; dx <= reach; ++dx)
        for (int dy = -reach; dy <= reach; ++dy) {
            const int sx = mx + dx, sy = my + dy;
            const double tx = (sx - sy) * 256.0, ty = (sx + sy) * 128.0;  // obere Ecke
            if (tx - 256 >= right || tx + 256 <= left || ty >= bottom || ty + 256 <= top) continue;
            const float x[4] = {sx_of(tx), sx_of(tx + 256), sx_of(tx), sx_of(tx - 256)};
            const float y[4] = {sy_of(ty), sy_of(ty + 128), sy_of(ty + 256), sy_of(ty + 128)};
            const TextureId f = tex.fog(*r, *scene.explored, sx, sy, view.fog_opaque);
            quad(ui, f, x, y, a, f ? with_alpha(0xffffffffu, view.opacity) : full);
        }
    const auto point = [&](double ux, double uy, float& x, float& y) {
        double lx = 0, ly = 0;
        mapdata::lens_pixel(ux, uy, lx, ly);
        x = sx_of(lx);
        y = sy_of(ly);
    };
    const uint32_t white = with_alpha(0xffffffffu, view.opacity);
    // Zeichen der Orte (SetMapIcon der Arten 1 bis 4), nur auf Aufgedecktem.
    for (const MapPlace& icon : scene.places) {
        if (!scene.explored->explored(icon.cx, icon.cy)) continue;
        const int image = icon.kind == 1 ? 125 : (icon.kind == 2 ? 126 : (icon.kind == 3 ? 139 : 138));
        const HudPiece* p = hud_piece(image);
        if (!p) continue;
        float x = 0, y = 0;
        point(game::cell_center_units(icon.cx), game::cell_center_units(icon.cy), x, y);
        draw_piece(ui, img, image, RectF{x - p->width() * 0.5f, y - p->height() * 0.5f, 0, 0}, a,
                   icon.kind >= 3 ? with_alpha(0xff00ff00u, view.opacity) : white);
    }
    const TextureId dot = tex.get(*r, "WORLDMAP_WAYPOINT.TGA");
    for (const MapDot& d : scene.dots) {
        float x = 0, y = 0;
        point(d.x, d.y, x, y);
        const float s = d.picture ? 48.0f : 6.0f;
        if (x < view.rect.x - s || x > view.rect.x + view.rect.w + s || y < view.rect.y - s ||
            y > view.rect.y + view.rect.h + s)
            continue;
        const TextureId t = d.picture ? tex.get(*r, d.picture) : dot;
        square(ui, t, x - s * 0.5f, y - s * 0.5f, s, s, a, with_alpha(d.color, view.opacity));
    }
    // Quests: Zeichen in Bildgröße in einem Kasten 16 x 16, daneben der Titel auf Grau. Das Original rückt Kästen, die
    // sich überdecken, auseinander; hier nicht.
    const TextStyle st = [] {
        TextStyle s;
        s.face = original_font_face(2);
        s.size = float(original_font_pixels(2));
        return s;
    }();
    for (const MapQuest& q : scene.quests) {
        float x = 0, y = 0;
        point(game::cell_center_units(q.cx), game::cell_center_units(q.cy), x, y);
        if (x < view.rect.x || x > view.rect.x + view.rect.w || y < view.rect.y || y > view.rect.y + view.rect.h)
            continue;
        const uint32_t color = with_alpha(map_quest_color(q), view.opacity);
        draw_piece(ui, img, q.main ? 138 : 139, RectF{x - 8, y - 8, 0, 0}, a, color);
        if (q.title.empty()) continue;
        const float w = ui.text_width(q.title, st);
        fill_rect(ui, RectF{x + 14, y - 8, w + 4, 20}, a, with_alpha(0x7f7f7f7fu, view.opacity));
        TextStyle title = st;
        title.color = color;
        ui.text(q.title, title, x + 16, y + 7, TextAlign::Left, 1.0f, a);
    }
    if (scene.markers[2].shown) {  // Nadel: 64 x 64 um ihren Weltpunkt
        float x = 0, y = 0;
        point(scene.markers[2].x, scene.markers[2].y, x, y);
        square(ui, tex.get(*r, "MOUSE_PUSHPIN.TGA"), x - 32, y - 32, 64, 64, a, white);
    }
    r->set_clip(nullptr);
}

}  // namespace sacred::hud
