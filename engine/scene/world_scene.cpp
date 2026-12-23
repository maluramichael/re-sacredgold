#include "scene/world_scene.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "scene/streamer.h"

namespace sacred::scene {
namespace {

// Reichweiten wie engine/world (WorldRenderer): Sprites ragen höchstens 2.034 Pixel über und 841 unter die Mitte
// ihrer Kettenzelle, 1.139 nach links und 1.080 nach rechts (OpenSacred docs/02 §5.6), Bodenhöhen bis 128.
constexpr double kReachUp = 2100, kReachDown = 900, kReachLeft = 1200, kReachRight = 1150;
constexpr double kHeightReach = 130;
constexpr int kWorldCells = kSectorGrid * kSectorCells;
constexpr uint32_t kTypeFadesBeforeFigures = 0x10;  // Items.pak +0x00, geprüft bei 0x63061D
constexpr size_t kFadePoints = 99;                  // 0x631665
constexpr float kFadeShareMax = 0.8f;               // 0x890820

struct UV {
    float u, v;
};

// UV-Tabelle der 18 Rauten (OpenSacred docs/02 §5.4, cWorldView-Konstruktor 0x624671..0x6247A1), wie
// engine/world/world.cpp, hier normiert auf ein 256er-Blatt: Zeile i = d / 2, Spalte j = d % 2, ungerade Zeilen um
// 52 Texel versetzt, Zuschläge 0,512 Texel. Reihenfolge links, oben, rechts, unten.
void diamond_uv(int d, UV out[4]) {
    const int i = d / 2, j = d % 2;
    const float base = float(104 * j + ((i & 1) ? 52 : 0));
    const float row = float(25 * i);
    constexpr float e = 0.512f, s = 1.0f / 256.0f;
    out[0] = {(base + 2.0f + e) * s, (row + 23.5f + e) * s};
    out[1] = {(base + 50.0f + e) * s, (row + 0.5f + e) * s};
    out[2] = {(base + 97.5f + e) * s, (row + 23.5f) * s};
    out[3] = {(base + 50.0f) * s, (row + 48.0f + e) * s};
}

int floor_div(double a, double b) {
    return int(std::floor(a / b));
}
int ceil_div(double a, double b) {
    return int(std::ceil(a / b));
}

uint32_t gray(uint8_t l) {
    return 0xFF000000u | uint32_t(l) << 16 | uint32_t(l) << 8 | uint32_t(l);
}

}  // namespace

uint32_t tree_fade_alpha(float distance, float reach, float at_point, float k) {
    const float t = (std::min)(1.0f, distance / reach);
    return (std::min)(255u, uint32_t((1.0f - k) * at_point + (255.0f - at_point) * t));
}

WorldScene::WorldScene(Renderer& r, const WorldData& world, game::SectorStore& store, TexturePages& pages,
                       Streamer* streamer)
    : r_(r), world_(world), store_(store), pages_(pages), streamer_(streamer), liquid_textures_(14 * 64, -2) {}

WorldScene::Range WorldScene::range_for(const game::View& v, double mx, double my) const {
    Range g;
    const double hw = v.width * 0.5 / v.zoom, hh = v.height * 0.5 / v.zoom;
    const double x0 = v.cam_x - hw - mx, x1 = v.cam_x + hw + mx;
    const double y0 = v.cam_y - hh - my, y1 = v.cam_y + hh + my;
    g.gd0 = floor_div(y0 - 48 - kHeightReach, 24);  // Raute der Zeile d: Y = 24 d bis 24 d + 48
    g.gd1 = ceil_div(y1 + kHeightReach, 24);
    g.gk0 = floor_div(x0 - 48, 48);
    g.gk1 = ceil_div(x1 + 48, 48);
    g.od0 = floor_div(y0 - kReachDown, 24);
    g.od1 = ceil_div(y1 + kReachUp, 24);
    g.ok0 = floor_div(x0 - kReachRight, 48);
    g.ok1 = ceil_div(x1 + kReachLeft, 48);
    const bool objects = draw_statics;
    g.d_lo = objects ? (std::min)(g.gd0, g.od0) : g.gd0;
    g.d_hi = objects ? (std::max)(g.gd1, g.od1) : g.gd1;
    g.k_lo = objects ? (std::min)(g.gk0, g.ok0) : g.gk0;
    g.k_hi = objects ? (std::max)(g.gk1, g.ok1) : g.gk1;
    return g;
}

void WorldScene::pump(const game::View& v) {
    stats_.uploads = 0;
    stats_.requested_sectors = 0;
    if (streamer_) {
        Streamer::SectorResult sr;
        while (streamer_->pop_sector(sr))
            if (sr.data) store_.insert(sr.x, sr.y, sr.data);
        Streamer::TextureResult tr;
        int n = 0;
        while (n < max_uploads && streamer_->pop_texture(tr)) {
            if (pages_.resident(tr.index)) continue;
            pages_.upload(tr.index, tr.image);
            ++n;
        }
        stats_.uploads = n;
    }
    // Sektoren des Zeichenbereichs (mit Vorlauf) und ein Rand darum.
    const double mx = prefetch_margin * v.width / v.zoom, my = prefetch_margin * v.height / v.zoom;
    const Range g = range_for(v, mx, my);
    const int cx0 = (g.d_lo + g.k_lo) / 2 - 1, cx1 = (g.d_hi + g.k_hi) / 2 + 1;
    const int cy0 = (g.d_lo - g.k_hi) / 2 - 1, cy1 = (g.d_hi - g.k_lo) / 2 + 1;
    const int sx0 = (std::max)(0, cx0 / kSectorCells - sector_margin);
    const int sx1 = (std::min)(kSectorGrid - 1, cx1 / kSectorCells + sector_margin);
    const int sy0 = (std::max)(0, cy0 / kSectorCells - sector_margin);
    const int sy1 = (std::min)(kSectorGrid - 1, cy1 / kSectorCells + sector_margin);
    int wanted = 0;
    for (int sy = sy0; sy <= sy1; ++sy)
        for (int sx = sx0; sx <= sx1; ++sx) {
            if (!store_.exists(sx, sy)) continue;
            ++wanted;
            if (store_.loaded(sx, sy)) continue;
            if (sectors_at_once_) {
                store_.get(sx, sy);
            } else if (streamer_) {
                streamer_->request_sector(sx, sy);
                ++stats_.requested_sectors;
            }
        }
    store_.set_max_sectors(size_t((std::max)(48, wanted + 8)));
    store_.trim(sx0, sy0, sx1, sy1);
    store_.tick();
}

const Cell* WorldScene::cell_at(int cx, int cy, const game::SectorData** owner) {
    if (cx < 0 || cy < 0 || cx >= kWorldCells || cy >= kWorldCells) return nullptr;
    const int sx = cx / kSectorCells, sy = cy / kSectorCells, id = sy * kSectorGrid + sx;
    const game::SectorData* s = nullptr;
    if (id == last_sector_id_) {
        s = last_sector_;
    } else {
        s = store_.peek(sx, sy);
        if (!s && store_.exists(sx, sy)) {
            s = store_.get(sx, sy);
            ++stats_.sync_sectors;
        }
        last_sector_id_ = id;
        last_sector_ = s;
    }
    if (owner) *owner = s;
    if (!s) return nullptr;
    return &s->ls.sector.cell(cx % kSectorCells, cy % kSectorCells);
}

bool WorldScene::building_admits(const CellRef& ref, const StaticObject& s, const StaticItemType& type) {
    // Wie WorldRenderer::building_admits (OpenSacred docs/re/drawing.md "Buildings: masks and layers"), aber mit
    // dem Zustand des Gebäudes aus dem Spiel statt fest 1.
    if (!(ref.cell->flags & 1)) return true;
    if (!((type.flags & (kTypeUnderlay | kTypeTopList)) || (s.flags & kStaticPart))) return true;
    const int ax = ref.cx + ref.cell->anchor_dx, ay = ref.cy + ref.cell->anchor_dy;
    const game::SectorData* owner = nullptr;
    if (!cell_at(ax, ay, &owner) || !owner) return true;
    const size_t idx = size_t(ay % kSectorCells) * kSectorCells + size_t(ax % kSectorCells);
    for (uint32_t i = owner->ls.static_start[idx]; i < owner->ls.static_start[idx + 1]; ++i) {
        const StaticObject& b = owner->ls.statics[i];
        if (b.flags & kStaticBuilding) {
            const uint16_t state = building_state ? building_state(b.index) : uint16_t(1);
            return s.mask == state;
        }
    }
    return true;
}

const TexRef* WorldScene::tex_draw(uint32_t index) {
    if (const TexRef* t = pages_.find(index)) return t;
    if (pages_.failed(index)) return nullptr;
    ++stats_.sync_textures;
    return pages_.get(index);
}

void WorldScene::tex_prefetch(uint32_t index) {
    if (!streamer_ || pages_.resident(index) || pages_.failed(index)) return;
    streamer_->request_texture(index);
    ++stats_.prefetches;
}

int WorldScene::classify(const float* xs, const float* ys, int n) const {
    float x0 = xs[0], x1 = xs[0], y0 = ys[0], y1 = ys[0];
    for (int i = 1; i < n; ++i) {
        x0 = (std::min)(x0, xs[i]);
        x1 = (std::max)(x1, xs[i]);
        y0 = (std::min)(y0, ys[i]);
        y1 = (std::max)(y1, ys[i]);
    }
    if (x1 >= 0 && y1 >= 0 && x0 <= view_w_ && y0 <= view_h_) return 2;
    if (x1 >= -pre_x_ && y1 >= -pre_y_ && x0 <= view_w_ + pre_x_ && y0 <= view_h_ + pre_y_) return 1;
    return 0;
}

void WorldScene::set_filter(TextureFilter f) {
    if (f == filter_) return;
    filter_ = f;
    r_.set_filter(f);
}

void WorldScene::set_alpha(bool on) {
    if (on == alpha_) return;
    alpha_ = on;
    r_.set_alpha_test(on, 0x40);
}

void WorldScene::draw_ground(const CellRef& ref) {
    const Cell& c = *ref.cell;
    if (!world_.tiles.valid(c.tile)) return;
    const TileInfo& t = world_.tiles.tile(c.tile);
    const double wx = cell_world_x(ref.cx, ref.cy), wy = cell_world_y(ref.cx, ref.cy);
    float xs[4], ys[4];
    for (int i = 0; i < 4; ++i) {
        xs[i] = sx(wx + kDiamondX[i]) + kD3d7Pixel;
        ys[i] = sy(wy + kDiamondY[i] - c.height[i]) + kD3d7Pixel;
    }
    const int cls = classify(xs, ys, 4);
    if (cls == 0) return;
    if (cls == 1) {
        tex_prefetch(t.texture);
        return;
    }
    const TexRef* tr = tex_draw(t.texture);
    if (!tr) return;
    UV uv[4];
    diamond_uv(t.diamond, uv);
    Vertex q[4];
    for (int i = 0; i < 4; ++i)
        q[i] = Vertex{xs[i], ys[i], 0, tr->map_u(uv[i].u), tr->map_v(uv[i].v), gray(c.light[i])};
    // Streifen links, oben, unten, rechts wie engine/world (docs/02 §5.3/§5.4).
    const Vertex tri[6] = {q[0], q[1], q[3], q[1], q[3], q[2]};
    set_filter(world_filter_);
    set_alpha(false);
    r_.draw_triangles(tr->id, tri, 6, BlendMode::Opaque, DepthMode::Off);
    ++stats_.ground_cells;
}

void WorldScene::draw_floor(const CellRef& ref, const FloorPatch& f) {
    // Farbe aus der Bildkachel mal Ecklicht, Alpha aus der Maskenkachel, ohne Maske das der Bildkachel
    // (openheilig formats/world-sectors.md "floor.pak", wie engine/world).
    const Cell& c = *ref.cell;
    if (!world_.tiles.valid(f.art)) return;
    const TileInfo& art = world_.tiles.tile(f.art);
    const bool has_mask = f.mask != 0 && world_.tiles.valid(f.mask);
    const double wx = cell_world_x(ref.cx, ref.cy), wy = cell_world_y(ref.cx, ref.cy);
    float xs[4], ys[4];
    for (int i = 0; i < 4; ++i) {
        xs[i] = sx(wx + kDiamondX[i]) + kD3d7Pixel;
        ys[i] = sy(wy + kDiamondY[i] - c.height[i]) + kD3d7Pixel;
    }
    const int cls = classify(xs, ys, 4);
    if (cls == 0) return;
    if (cls == 1) {
        tex_prefetch(art.texture);
        if (has_mask) tex_prefetch(world_.tiles.tile(f.mask).texture);
        return;
    }
    const TexRef* ta = tex_draw(art.texture);
    if (!ta) return;
    const TexRef* tm = has_mask ? tex_draw(world_.tiles.tile(f.mask).texture) : nullptr;
    UV uv[4], uv2[4] = {};
    diamond_uv(art.diamond, uv);
    if (tm) diamond_uv(world_.tiles.tile(f.mask).diamond, uv2);
    set_filter(world_filter_);
    set_alpha(false);
    if (tm) {
        Vertex2 q[4];
        for (int i = 0; i < 4; ++i)
            q[i] = Vertex2{xs[i],
                           ys[i],
                           0,
                           ta->map_u(uv[i].u),
                           ta->map_v(uv[i].v),
                           tm->map_u(uv2[i].u),
                           tm->map_v(uv2[i].v),
                           gray(c.light[i])};
        const Vertex2 tri[6] = {q[0], q[1], q[3], q[1], q[3], q[2]};
        r_.draw_triangles_masked(ta->id, tm->id, tri, 6, BlendMode::Alpha, DepthMode::Off);
    } else {
        Vertex q[4];
        for (int i = 0; i < 4; ++i)
            q[i] = Vertex{xs[i], ys[i], 0, ta->map_u(uv[i].u), ta->map_v(uv[i].v), gray(c.light[i])};
        const Vertex tri[6] = {q[0], q[1], q[3], q[1], q[3], q[2]};
        r_.draw_triangles(ta->id, tri, 6, BlendMode::Alpha, DepthMode::Off);
    }
    ++stats_.floor_patches;
}

void WorldScene::draw_liquid(const CellRef& ref, double time_s) {
    // OpenSacred docs/re/liquids.md wie engine/world: Material nach Natur aus keyx, Bild aus der Uhr (alle Bilder in
    // 2.048 ms), ein Bild über 4 x 4 Zellen, flach auf Höhe 0, Eckalpha = Betthöhe * Materialfaktor, weiß.
    const Cell& c = *ref.cell;
    const SectorKey& key = ref.sector->ls.sector.key;
    const int mat_index = c.nature() == 0x90 ? key.liquid_a : key.liquid_b;
    const LiquidMaterial& mat = liquid_material(mat_index);
    const uint64_t ms = uint64_t((std::max)(0.0, time_s) * 1000.0);
    const int phase = int((ms >> 1) & 0x3FF);
    const int frame = phase * mat.frames / 1024;
    const int mi = (mat_index >= 0 && mat_index < 14) ? mat_index : 0;
    int& tex_index = liquid_textures_[size_t(mi * 64 + frame)];
    if (tex_index == -2) {
        char name[48];
        std::snprintf(name, sizeof(name), "%s%02d.TGA", mat.series, frame);
        tex_index = world_.textures.find(name);
    }
    if (tex_index < 0) return;
    const double wx = cell_world_x(ref.cx, ref.cy), wy = cell_world_y(ref.cx, ref.cy);
    float xs[4], ys[4];
    for (int i = 0; i < 4; ++i) {
        xs[i] = sx(wx + kDiamondX[i]) + kD3d7Pixel;
        ys[i] = sy(wy + kDiamondY[i]) + kD3d7Pixel;
    }
    const int cls = classify(xs, ys, 4);
    if (cls == 0) return;
    if (cls == 1) {
        tex_prefetch(uint32_t(tex_index));
        return;
    }
    const TexRef* tr = tex_draw(uint32_t(tex_index));
    if (!tr) return;
    const float bu = float(ref.cx & 3) * 0.25f, bv = float(ref.cy & 3) * 0.25f;
    const float gu[4] = {0, 0, 1, 1}, gv[4] = {1, 0, 0, 1};
    Vertex q[4];
    for (int i = 0; i < 4; ++i) {
        const int a = (std::max)(0, (std::min)(255, int(c.height[i]) * mat.alpha_factor));
        q[i] = Vertex{xs[i],
                      ys[i],
                      0,
                      tr->map_u(bu + gu[i] * 0.25f),
                      tr->map_v(bv + gv[i] * 0.25f),
                      (uint32_t(a) << 24) | 0xFFFFFFu};
    }
    const Vertex tri[6] = {q[0], q[1], q[3], q[1], q[3], q[2]};
    set_filter(world_filter_);
    set_alpha(false);
    r_.draw_triangles(tr->id, tri, 6, BlendMode::Alpha, DepthMode::Off);
    ++stats_.liquid_cells;
}

uint32_t WorldScene::faded_color(float x, float y) {
    // 0x630626 bis 0x6307BB: Kasten halboffen, Abstand ganzzahlig gerundet, Alpha abgeschnitten.
    const float reach = fade_radius * float(zoom_);
    const int box = int(reach);
    uint32_t alpha = 255;
    for (FadePoint& p : fade_points_) {
        if (!(float(p.x - box) < x && float(p.x + box) >= x && float(p.y - box) < y && float(p.y + box) > y)) continue;
        const int dx = int(x) - p.x, dy = int(y) - p.y;
        const float d = float(std::lround(std::sqrt(double(dx) * dx + double(dy) * dy)));
        alpha = tree_fade_alpha(d, reach, fade_alpha, p.k);
        ++p.corners;
        ++stats_.faded_corners;
    }
    return (alpha << 24) | 0xFFFFFFu;
}

void WorldScene::draw_sprite(const StaticObject& s, const StaticItemType& type) {
    // Ecke (0, 0) auf der Lage des Statics, Stücke eins zu eins aus den MIX-Atlanten, Alphatest > 0x40, dann
    // gemischt (OpenSacred docs/02 §3.3, §6.1, docs/re/drawing.md "Blending").
    const Sprite& sp = world_.sprites.sprite(type.sprite);
    bool drawn = false;
    const bool fades = (type.flags & kTypeFadesBeforeFigures) != 0 && !fade_points_.empty();
    for (uint32_t k = 0; k < sp.piece_count; ++k) {
        const SpritePiece& p = world_.sprites.piece(sp.first_piece + k);
        const float x0 = sx(double(s.x) + p.x0), y0 = sy(double(s.y) + p.y0);
        const float x1 = sx(double(s.x) + p.x1), y1 = sy(double(s.y) + p.y1);
        const float xs[2] = {x0, x1}, ys[2] = {y0, y1};
        const int cls = classify(xs, ys, 2);
        if (cls == 0) continue;
        if (cls == 1) {
            tex_prefetch(p.texture);
            continue;
        }
        const TexRef* tr = tex_draw(p.texture);
        if (!tr) continue;
        const float u0 = tr->map_u(p.u0), v0 = tr->map_v(p.v0), u1 = tr->map_u(p.u1), v1 = tr->map_v(p.v1);
        Vertex tl{x0, y0, 0, u0, v0, 0xFFFFFFFFu}, tr_{x1, y0, 0, u1, v0, 0xFFFFFFFFu};
        Vertex bl{x0, y1, 0, u0, v1, 0xFFFFFFFFu}, br{x1, y1, 0, u1, v1, 0xFFFFFFFFu};
        if (fades)
            for (Vertex* v : {&tl, &tr_, &bl, &br}) v->color = faded_color(v->x, v->y);
        const Vertex tri[6] = {tl, tr_, bl, tr_, bl, br};
        set_filter(TextureFilter::Point);
        set_alpha(true);
        r_.draw_triangles(tr->id, tri, 6, BlendMode::Alpha, DepthMode::Off);
        drawn = true;
    }
    if (drawn) ++stats_.sprites;
    // Nach jedem Sprite, auch ohne Flag (0x6309B5 bis 0x630A28).
    for (FadePoint& p : fade_points_)
        if (p.corners && sp.piece_count)
            p.k = (std::min)(kFadeShareMax, p.k + float(p.corners) / float(sp.piece_count * 4));
}

void WorldScene::draw_miniature(const StaticObject& s, const StaticItemType& type) {
    // Wie engine/world (openheilig statics.gd-Kopf, OpenSacred docs/02 §6.1): Quadrat aus dem Atlas des Typs,
    // obere linke Ecke auf der Lage, mit Flag 0x40 Bild 0 des Rasters, gedreht um die Lage; ohne Alphatest.
    float w, h, su, sv, angle = 0;
    if (s.flags & kStaticMiniAnimated) {
        if (s.mini[0] == 0 || s.mini[1] == 0) return;
        w = 256.0f / s.mini[0];
        h = 256.0f / s.mini[1];
        su = sv = 0;
        angle = float(s.mini[2]) * 6.2831853f / 256.0f;
    } else {
        w = h = float(s.mini[2]);
        su = float(s.mini[0]);
        sv = float(s.mini[1]);
    }
    if (w <= 0 || h <= 0) return;
    const float cs = std::cos(angle), sn = std::sin(angle);
    const float cx[4] = {0, w, 0, w}, cy[4] = {0, 0, h, h};
    float xs[4], ys[4];
    for (int i = 0; i < 4; ++i) {
        const float rx = cx[i] * cs + cy[i] * sn, ry = cy[i] * cs - cx[i] * sn;
        xs[i] = sx(double(s.x) + rx);
        ys[i] = sy(double(s.y) + ry);
    }
    const int cls = classify(xs, ys, 4);
    if (cls == 0) return;
    if (cls == 1) {
        tex_prefetch(type.mini_atlas);
        return;
    }
    const TexRef* tr = tex_draw(type.mini_atlas);
    if (!tr) return;
    Vertex q[4];
    for (int i = 0; i < 4; ++i)
        q[i] = Vertex{xs[i], ys[i], 0, tr->map_u((su + cx[i]) / 256.0f), tr->map_v((sv + cy[i]) / 256.0f), 0xFFFFFFFFu};
    const Vertex tri[6] = {q[0], q[1], q[2], q[1], q[2], q[3]};
    set_filter(world_filter_);
    set_alpha(false);
    r_.draw_triangles(tr->id, tri, 6, BlendMode::Alpha, DepthMode::Off);
    ++stats_.miniatures;
}

void WorldScene::draw_shadow(const StaticObject& s, const StaticItemType& type) {
    // OpenSacred docs/re/drawing.md "The statics' shadows", wie engine/world: Zelle des Atlas SHADOW_TREE00
    // (16 x 16), Fuß (2 dx, 2 dy), Form 0 oben von 2 dx - s bis 2 dx + s, sonst 2 dx bis 2 dx + 2 s.
    if (world_.shadow_atlas < 0 || type.shadow_size == 0) return;
    const double fx = 2.0 * type.shadow_dx, fy = 2.0 * type.shadow_dy, sz = type.shadow_size;
    const double top_l = type.shadow_shape == 0 ? fx - sz : fx, top_r = type.shadow_shape == 0 ? fx + sz : fx + 2 * sz;
    const float xs[4] = {sx(s.x + top_l), sx(s.x + top_r), sx(s.x + fx - sz), sx(s.x + fx + sz)};
    const float ys[4] = {sy(s.y + fy - sz), sy(s.y + fy - sz), sy(s.y + fy), sy(s.y + fy)};
    const int cls = classify(xs, ys, 4);
    if (cls == 0) return;
    if (cls == 1) {
        tex_prefetch(uint32_t(world_.shadow_atlas));
        return;
    }
    const TexRef* tr = tex_draw(uint32_t(world_.shadow_atlas));
    if (!tr) return;
    // NOLINTNEXTLINE(bugprone-integer-division): die Zeile im Raster der Schattenbilder
    const float u0 = float(type.shadow_cell % 16) / 16.0f, v0 = float(type.shadow_cell / 16) / 16.0f;
    const float u1 = u0 + 1.0f / 16.0f, v1 = v0 + 1.0f / 16.0f;
    const Vertex tl{xs[0], ys[0], 0, tr->map_u(u0), tr->map_v(v0), 0xFFFFFFFFu};
    const Vertex tr_{xs[1], ys[1], 0, tr->map_u(u1), tr->map_v(v0), 0xFFFFFFFFu};
    const Vertex bl{xs[2], ys[2], 0, tr->map_u(u0), tr->map_v(v1), 0xFFFFFFFFu};
    const Vertex br{xs[3], ys[3], 0, tr->map_u(u1), tr->map_v(v1), 0xFFFFFFFFu};
    const Vertex tri[6] = {tl, tr_, bl, tr_, bl, br};
    set_filter(TextureFilter::Point);
    set_alpha(false);
    r_.draw_triangles(tr->id, tri, 6, BlendMode::Alpha, DepthMode::Off);
    ++stats_.shadows;
}

void WorldScene::draw_entry(const Entry& e, const std::vector<SceneObject>& objects) {
    switch (e.kind) {
        case 8:
            if (draw_shadows) draw_shadow(*e.object, *e.type);
            break;
        case 2:
            draw_miniature(*e.object, *e.type);
            break;
        case 0x11:
            if (draw_shadows) draw_shadow(*e.object, *e.type);
            draw_sprite(*e.object, *e.type);
            break;
        case 0x40: {
            const SceneObject& o = objects[size_t(e.object_index)];
            if (o.draw) {
                o.draw(r_);
                // Das Objekt stellt Filter und Alphatest selbst; danach wieder bekannt setzen.
                r_.set_filter(filter_);
                r_.set_alpha_test(alpha_, 0x40);
            }
            ++stats_.objects;
            if (fade_trees && o.fades && fade_points_.size() < kFadePoints)
                fade_points_.push_back({int(o.fade_x), int(o.fade_y), 0, 0.0f});
            break;
        }
        default:
            draw_sprite(*e.object, *e.type);
            break;
    }
}

void WorldScene::render(const game::View& v, double time_s, const std::vector<SceneObject>& objects) {
    const int uploads = stats_.uploads, requested = stats_.requested_sectors;
    stats_ = SceneStats{};
    lights_.clear();
    stats_.uploads = uploads;
    stats_.requested_sectors = requested;
    pages_.begin_frame();
    fade_points_.clear();
    last_sector_id_ = -1;
    last_sector_ = nullptr;
    cam_x_ = v.cam_x;
    cam_y_ = v.cam_y;
    zoom_ = v.zoom > 0.05 ? v.zoom : 0.05;
    half_w_ = v.width / 2.0;
    half_h_ = v.height / 2.0;
    view_w_ = float(v.width);
    view_h_ = float(v.height);
    pre_x_ = float(prefetch_margin * v.width);
    pre_y_ = float(prefetch_margin * v.height);
    world_filter_ = zoom_ > linear_above ? TextureFilter::Linear : TextureFilter::Point;
    filter_ = TextureFilter::Point;
    alpha_ = false;
    r_.set_filter(filter_);
    r_.set_alpha_test(false, 0x40);

    const Range g = range_for(v, prefetch_margin * v.width / zoom_, prefetch_margin * v.height / zoom_);
    std::vector<CellRef> floor_cells, liquid_cells;
    std::vector<Entry> lists[5], under_liquid;
    const bool objects_on = draw_statics;
    for (int d = g.d_lo; d <= g.d_hi; ++d) {
        const bool row_ground = d >= g.gd0 && d <= g.gd1, row_obj = objects_on && d >= g.od0 && d <= g.od1;
        const int cx_lo = ceil_div(double(d + g.k_lo), 2.0), cx_hi = floor_div(double(d + g.k_hi), 2.0);
        for (int cx = cx_lo; cx <= cx_hi; ++cx) {
            const int cy = d - cx, k = cx - cy;
            const game::SectorData* owner = nullptr;
            const Cell* cell = cell_at(cx, cy, &owner);
            if (!cell) continue;
            ++stats_.cells_walked;
            const CellRef ref{cx, cy, owner, cell};
            const size_t idx = size_t(cy % kSectorCells) * kSectorCells + size_t(cx % kSectorCells);
            if (row_ground && k >= g.gk0 && k <= g.gk1) {
                draw_ground(ref);
                if (owner->ls.floor_start[idx] != owner->ls.floor_start[idx + 1]) floor_cells.push_back(ref);
                if (cell->is_liquid()) liquid_cells.push_back(ref);
            }
            if (!row_obj || k < g.ok0 || k > g.ok1) continue;
            for (uint32_t i = owner->ls.static_start[idx]; i < owner->ls.static_start[idx + 1]; ++i) {
                const StaticObject& s = owner->ls.statics[i];
                const StaticItemType& type = world_.items.type(s.type);
                const int list = static_draw_list(s, type);
                if (list < 0) continue;
                if (static_shadow_in_list1(s, type)) lists[1].push_back({&s, &type, 8, -1});
                if (!building_admits(ref, s, type)) continue;
                if ((type.flags & kTypeLight) && type.light_radius > 10)
                    lights_.push_back({double(s.x), double(s.y), type.light_radius});
                const bool mini = (s.flags & kStaticMiniature) != 0;
                if (!mini && (!world_.sprites.valid(type.sprite) || type.sprite == 0 ||
                              world_.sprites.sprite(type.sprite).piece_count == 0)) {
                    ++stats_.missing_sprites;
                    continue;
                }
                uint8_t kind = mini ? 2 : 1;
                if (!mini && (type.flags & kTypeShadow) && !(s.flags & kStaticNoShadow) && s.mask >= 2) kind = 0x11;
                ++stats_.list_counts[list];
                if (mini && list == 0 && cell->is_liquid() && (type.flags & kTypeUnderlay))
                    under_liquid.push_back({&s, &type, kind, -1});
                else
                    lists[list].push_back({&s, &type, kind, -1});
            }
            // Bewegliche Objekte der Zelle nach ihren Statics in Liste 3 (docs/re/drawing.md "The models").
            for (size_t o = 0; o < objects.size(); ++o)
                if (objects[o].cx == cx && objects[o].cy == cy) lists[3].push_back({nullptr, nullptr, 0x40, int(o)});
        }
    }
    stats_.list_counts[1] = int(lists[1].size());

    if (draw_floors) {
        for (const CellRef& ref : floor_cells) {
            const size_t idx = size_t(ref.cy % kSectorCells) * kSectorCells + size_t(ref.cx % kSectorCells);
            for (uint32_t i = ref.sector->ls.floor_start[idx]; i < ref.sector->ls.floor_start[idx + 1]; ++i)
                draw_floor(ref, ref.sector->ls.floors[i]);
        }
    }
    for (const Entry& e : under_liquid) draw_entry(e, objects);
    if (draw_liquids)
        for (const CellRef& ref : liquid_cells) draw_liquid(ref, time_s);
    for (int l = 0; l < 5; ++l)
        for (const Entry& e : lists[l]) draw_entry(e, objects);
    set_alpha(false);
}

}  // namespace sacred::scene
