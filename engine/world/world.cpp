#include "world/world.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>

#include "assets/vfs.h"
#include "world/raster.h"

namespace sacred {
namespace {

// Weit genug, damit Sprites aus Zellen außerhalb des Bildes noch hineinragen: OpenSacred docs/02 §5.6 misst
// über alle 6.050 Sektoren höchstens 2.034 Pixel nach oben, 841 nach unten, 1.139 nach links und 1.080 nach
// rechts von der Mitte der Kettenzelle (Zoom 1). Bodenhöhen reichen höchstens 128 Pixel.
constexpr double kReachUp = 2100, kReachDown = 900, kReachLeft = 1200, kReachRight = 1150;
constexpr double kHeightReach = 130;
constexpr int kWorldCells = kSectorGrid * kSectorCells;
constexpr size_t kMaxSectors = 40;

// Die 14 Materialien, OpenSacred docs/02 §5.2 "Liquid materials".
const LiquidMaterial kLiquids[14] = {
    {"B_WATER", 50, -12},  {"B_WATER", 50, -12},    {"C_WATER", 50, -12}, {"D_WATER", 50, -12},
    {"A_LAVA", 50, -255},  {"B_LAVA", 50, -255},    {"C_LAVA", 20, -255}, {"A_SCHWEFEL", 20, -255},
    {"D_LAVA", 50, -255},  {"E_WATER", 50, -255},   {"F_WATER", 50, -24}, {"G_WATER", 50, -12},
    {"E_LAVA", 50, -255},  {"B_WATER", 50, -12},
};

struct UV {
    float u, v;
};

// UV-Tabelle der 18 Rauten in Texeln eines 256er-Blatts, Reihenfolge links, oben, rechts, unten.
// Aus dem cWorldView-Konstruktor 0x624671..0x6247A1 nach OpenSacred docs/02 §5.4: Zeile i = d / 2,
// Spalte j = d % 2, ungerade Zeilen um 52 Texel versetzt; die Zuschläge von 0,002 (x 256 = 0,512 Texel)
// stehen an denselben Koordinaten wie dort.
void diamond_uv(int d, float scale_u, float scale_v, UV out[4]) {
    const int i = d / 2, j = d % 2;
    const float base = float(104 * j + ((i & 1) ? 52 : 0));
    const float row = float(25 * i);
    constexpr float e = 0.512f;
    out[0] = {(base + 2.0f + e) * scale_u, (row + 23.5f + e) * scale_v};   // links
    out[1] = {(base + 50.0f + e) * scale_u, (row + 0.5f + e) * scale_v};   // oben
    out[2] = {(base + 97.5f + e) * scale_u, (row + 23.5f) * scale_v};      // rechts
    out[3] = {(base + 50.0f) * scale_u, (row + 48.0f + e) * scale_v};      // unten
}

// Rautenecken relativ zur Zellmitte, Reihenfolge links, oben, rechts, unten. Das Original nimmt
// +-48,2/+-24,2 (leichte Überlappung gegen Lücken, docs/02 §5.3); mit der Füllregel des Rasterizers reichen
// die genauen Werte.
const float kCornerX[4] = {-48.0f, 0.0f, 48.0f, 0.0f};
const float kCornerY[4] = {0.0f, -24.0f, 0.0f, 24.0f};

int floor_div(double a, double b) { return int(std::floor(a / b)); }
int ceil_div(double a, double b) { return int(std::ceil(a / b)); }

}  // namespace

const LiquidMaterial& liquid_material(int index) { return kLiquids[(index >= 0 && index < 14) ? index : 0]; }

WorldData::WorldData(const Vfs& vfs)
    : sectors(vfs.require("World/sectors.keyx"), vfs.require("World/sectors.wldx")),
      statics(vfs.require("World/Static.PAK")),
      floors(vfs.require("World/Floor.PAK")),
      tiles(vfs.require("PAK/tiles.pak")),
      sprites(vfs.require("PAK/mixed.pak")),
      items(vfs.require("PAK/Items.pak")),
      textures(vfs.require("PAK/texture.pak")) {
    shadow_atlas = textures.find("SHADOW_TREE00.TGA");
}

LoadedSector load_sector(const WorldData& world, const SectorKey& key) {
    LoadedSector ls;
    ls.sector = world.sectors.load(key);
    ls.sector.raw.clear();
    ls.sector.raw.shrink_to_fit();
    const size_t n = ls.sector.cells.size();
    ls.floor_start.resize(n + 1);
    ls.static_start.resize(n + 1);
    const uint32_t floor_count = world.floors.count(), static_count = world.statics.count();
    for (size_t i = 0; i < n; ++i) {
        const Cell& c = ls.sector.cells[i];
        ls.floor_start[i] = uint32_t(ls.floors.size());
        // Ketten sind lineare Listen ohne Mehrfachverweise (OpenSacred docs/02 §5.5); die Obergrenze schützt
        // nur gegen kaputte Daten.
        for (uint32_t f = c.first_floor, guard = 0; f != 0 && f < floor_count && guard < 4096; ++guard) {
            ls.floors.push_back(world.floors.get(f));
            f = ls.floors.back().next;
        }
        ls.static_start[i] = uint32_t(ls.statics.size());
        for (uint32_t s = c.first_static, guard = 0; s != 0 && s < static_count && guard < 4096; ++guard) {
            ls.statics.push_back(world.statics.get(s));
            s = ls.statics.back().next;
        }
    }
    ls.floor_start[n] = uint32_t(ls.floors.size());
    ls.static_start[n] = uint32_t(ls.statics.size());
    return ls;
}

int static_draw_list(const StaticObject& s, const StaticItemType& type) {
    if (s.flags & kStaticNotDrawn) return -1;
    if (type.flags & kTypeUnderlay) return ((s.flags & kStaticMiniature) || s.mask == 1) ? 0 : 2;
    if (type.flags & kTypeTopList) return 4;
    return 3;
}

bool static_shadow_in_list1(const StaticObject& s, const StaticItemType& type) {
    return (type.flags & kTypeShadow) && !(s.flags & kStaticNoShadow) && s.mask == 1;
}

WorldRenderer::WorldRenderer(const WorldData& world, size_t texture_budget)
    : world_(world), textures_(world.textures, texture_budget) {}

const LoadedSector* WorldRenderer::sector(int x, int y) {
    const SectorKey* key = world_.sectors.find(x, y);
    if (!key) return nullptr;
    const int id = y * kSectorGrid + x;
    sector_used_[id] = frame_;
    auto it = sectors_.find(id);
    if (it != sectors_.end()) return it->second.get();
    if (sectors_.size() >= kMaxSectors) {  // am längsten unbenutzten Sektor freigeben
        int oldest = -1;
        uint64_t when = UINT64_MAX;
        for (const auto& kv : sectors_) {
            const uint64_t u = sector_used_[kv.first];
            if (u < when && u < frame_) {  // nie einen Sektor, den dieses Bild schon benutzt
                when = u;
                oldest = kv.first;
            }
        }
        if (oldest >= 0) sectors_.erase(oldest);
    }
    auto ls = std::make_shared<LoadedSector>(load_sector(world_, *key));
    ++stats_.sectors_loaded;
    return sectors_.emplace(id, std::move(ls)).first->second.get();
}

const Cell* WorldRenderer::cell_at(int cx, int cy, const LoadedSector** owner) {
    if (cx < 0 || cy < 0 || cx >= kWorldCells || cy >= kWorldCells) return nullptr;
    const LoadedSector* ls = sector(cx / kSectorCells, cy / kSectorCells);
    if (owner) *owner = ls;
    if (!ls) return nullptr;
    return &ls->sector.cell(cx % kSectorCells, cy % kSectorCells);
}

bool WorldRenderer::building_admits(const CellRef& ref, const StaticObject& s, const StaticItemType& type) {
    // OpenSacred docs/re/drawing.md "Buildings: masks and layers": in einer Gebäudezelle (Flags Bit 0) kommt
    // ein Static der Listen 0, 2, 4 (Typbit 0x4 oder 0x800000) oder mit Flag 0x8 nur dann, wenn seine Maske
    // dem Zustand des Gebäudes gleicht; die übrigen immer. Gebäude = erstes Static mit Flag 0x10 in der Kette
    // der Ankerzelle (Zelle + Versatz +0x1C/+0x1D). Zustand: Triggers.PAK +0x0A, in jedem Datensatz der
    // Datei 1 (docs/02 §5.5) und 1, solange der Held draußen ist; ohne Spielablauf bleibt er 1.
    if (!(ref.cell->flags & 1)) return true;
    if (!((type.flags & (kTypeUnderlay | kTypeTopList)) || (s.flags & kStaticPart))) return true;
    const LoadedSector* owner = nullptr;
    const int ax = ref.cx + ref.cell->anchor_dx, ay = ref.cy + ref.cell->anchor_dy;
    if (!cell_at(ax, ay, &owner) || !owner) return true;
    const size_t idx = size_t(ay % kSectorCells) * kSectorCells + size_t(ax % kSectorCells);
    for (uint32_t i = owner->static_start[idx]; i < owner->static_start[idx + 1]; ++i) {
        if (owner->statics[i].flags & kStaticBuilding) {
            constexpr uint16_t kOutsideState = 1;
            return s.mask == kOutsideState;
        }
    }
    return true;  // kein Gebäude gefunden: wie im Original zugelassen
}

void WorldRenderer::draw_ground(Image& dst, const CellRef& ref) {
    const Cell& c = *ref.cell;
    if (!world_.tiles.valid(c.tile)) return;
    const TileInfo& t = world_.tiles.tile(c.tile);
    std::shared_ptr<const Image> sheet = textures_.get(t.texture);
    if (!sheet) return;
    UV uv[4];
    diamond_uv(t.diamond, sheet->width / 256.0f, sheet->height / 256.0f, uv);
    const double wx = cell_world_x(ref.cx, ref.cy), wy = cell_world_y(ref.cx, ref.cy);
    RasterVertex v[4];
    for (int i = 0; i < 4; ++i) {
        v[i].x = sx(wx + kCornerX[i]);
        v[i].y = sy(wy + kCornerY[i] - c.height[i]);
        v[i].u = uv[i].u;
        v[i].v = uv[i].v;
        v[i].shade = c.light[i] / 255.0f;
    }
    RasterState st;
    st.texture = sheet.get();
    st.mode = RasterMode::Opaque;
    // Streifen links, oben, unten, rechts (Eckenreihenfolge des Originals, docs/02 §5.3/§5.4).
    raster_strip(dst, v[0], v[1], v[3], v[2], st);
    ++stats_.ground_cells;
}

void WorldRenderer::draw_floor(Image& dst, const CellRef& ref, const FloorPatch& f) {
    // openheilig formats/world-sectors.md "floor.pak": Farbe aus der Bildkachel mal Ecklicht, Alpha aus der
    // Maskenkachel; ohne Maske das Alpha der Bildkachel (OpenSacred docs/02 §5.6, Punkt 3).
    const Cell& c = *ref.cell;
    // Bildkachel 0 kommt in 3.369 Auflagen vor, alle mit Maske (belegt, test_world); sie ist eine gewöhnliche
    // Kachel (iso00.tga) und wird gezeichnet (vermutet: das Original prüft hier nicht auf 0).
    if (!world_.tiles.valid(f.art)) return;
    const TileInfo& art = world_.tiles.tile(f.art);
    std::shared_ptr<const Image> art_img = textures_.get(art.texture);
    if (!art_img) return;
    std::shared_ptr<const Image> mask_img;
    UV uv[4], uv2[4] = {};
    diamond_uv(art.diamond, art_img->width / 256.0f, art_img->height / 256.0f, uv);
    if (f.mask != 0 && world_.tiles.valid(f.mask)) {
        const TileInfo& m = world_.tiles.tile(f.mask);
        mask_img = textures_.get(m.texture);
        if (mask_img) diamond_uv(m.diamond, mask_img->width / 256.0f, mask_img->height / 256.0f, uv2);
    }
    const double wx = cell_world_x(ref.cx, ref.cy), wy = cell_world_y(ref.cx, ref.cy);
    RasterVertex v[4];
    for (int i = 0; i < 4; ++i) {
        v[i].x = sx(wx + kCornerX[i]);
        v[i].y = sy(wy + kCornerY[i] - c.height[i]);
        v[i].u = uv[i].u;
        v[i].v = uv[i].v;
        v[i].u2 = uv2[i].u;
        v[i].v2 = uv2[i].v;
        v[i].shade = c.light[i] / 255.0f;
    }
    RasterState st;
    st.texture = art_img.get();
    st.mask = mask_img.get();
    st.mode = mask_img ? RasterMode::MaskAlpha : RasterMode::TexAlpha;
    raster_strip(dst, v[0], v[1], v[3], v[2], st);
    ++stats_.floor_patches;
}

void WorldRenderer::draw_liquid(Image& dst, const CellRef& ref, double time_s) {
    // OpenSacred docs/re/liquids.md: Material aus dem Sektorschlüssel nach Natur, Bild der Folge aus der Uhr
    // (alle Bilder in 2.048 ms), ein Bild über 4 x 4 Zellen, Oberfläche flach auf Höhe 0, Eckalpha aus der
    // Betthöhe mal Materialfaktor, Farbe weiß (Tag).
    const Cell& c = *ref.cell;
    const SectorKey& key = ref.sector->sector.key;
    const int mat_index = c.nature() == 0x90 ? key.liquid_a : key.liquid_b;
    const LiquidMaterial& mat = liquid_material(mat_index);
    const uint64_t ms = uint64_t((std::max)(0.0, time_s) * 1000.0);
    const int phase = int((ms >> 1) & 0x3FF);
    const int frame = phase * mat.frames / 1024;
    const int key_id = mat_index * 64 + frame;
    auto it = liquid_textures_.find(key_id);
    if (it == liquid_textures_.end()) {
        char name[48];
        std::snprintf(name, sizeof(name), "%s%02d.TGA", mat.series, frame);
        it = liquid_textures_.emplace(key_id, world_.textures.find(name)).first;
    }
    if (it->second < 0) return;
    std::shared_ptr<const Image> tex = textures_.get(uint32_t(it->second));
    if (!tex) return;
    // Teilzelle (cx & 3, cy & 3); u entlang x, v entlang y (Richtung im Original nicht geprüft, liquids.md).
    const float tu = tex->width / 4.0f, tv = tex->height / 4.0f;
    const float bu = float(ref.cx & 3) * tu, bv = float(ref.cy & 3) * tv;
    // Ecken links (gx-, gy+), oben (gx-, gy-), rechts (gx+, gy-), unten (gx+, gy+) einer Zelle im Gitter.
    const float gu[4] = {0, 0, 1, 1}, gv[4] = {1, 0, 0, 1};
    const double wx = cell_world_x(ref.cx, ref.cy), wy = cell_world_y(ref.cx, ref.cy);
    RasterVertex v[4];
    for (int i = 0; i < 4; ++i) {
        v[i].x = sx(wx + kCornerX[i]);
        v[i].y = sy(wy + kCornerY[i]);
        v[i].u = bu + gu[i] * tu;
        v[i].v = bv + gv[i] * tv;
        const int a = (std::max)(0, (std::min)(255, int(c.height[i]) * mat.alpha_factor));
        v[i].alpha = a / 255.0f;
    }
    RasterState st;
    st.texture = tex.get();
    st.mode = RasterMode::TexAlpha;
    st.wrap = true;
    raster_strip(dst, v[0], v[1], v[3], v[2], st);
    ++stats_.liquid_cells;
}

void WorldRenderer::draw_sprite(Image& dst, const StaticObject& s, const StaticItemType& type) {
    // Sprite mit seiner Ecke (0, 0) auf der Lage des Statics, Stücke eins zu eins aus den MIX-Atlanten
    // (OpenSacred docs/02 §3.3 und §6.1), Alphatest > 0x40, dann gemischt (docs/re/drawing.md "Blending").
    const Sprite& sp = world_.sprites.sprite(type.sprite);
    const double ox = s.x, oy = s.y;
    for (uint32_t k = 0; k < sp.piece_count; ++k) {
        const SpritePiece& p = world_.sprites.piece(sp.first_piece + k);
        const float x0 = sx(ox + p.x0), y0 = sy(oy + p.y0), x1 = sx(ox + p.x1), y1 = sy(oy + p.y1);
        if (x1 < 0 || y1 < 0 || x0 >= dst.width || y0 >= dst.height) continue;
        std::shared_ptr<const Image> atlas = textures_.get(p.texture);
        if (!atlas) continue;
        const float u0 = p.u0 * atlas->width, v0 = p.v0 * atlas->height;
        const float u1 = p.u1 * atlas->width, v1 = p.v1 * atlas->height;
        RasterVertex tl, tr, bl, br;
        tl.x = bl.x = x0;
        tr.x = br.x = x1;
        tl.y = tr.y = y0;
        bl.y = br.y = y1;
        tl.u = bl.u = u0;
        tr.u = br.u = u1;
        tl.v = tr.v = v0;
        bl.v = br.v = v1;
        RasterState st;
        st.texture = atlas.get();
        st.mode = RasterMode::TexAlphaTest;
        raster_strip(dst, tl, tr, bl, br, st);
    }
    ++stats_.sprites;
}

void WorldRenderer::draw_miniature(Image& dst, const StaticObject& s, const StaticItemType& type) {
    // Quadrat aus dem Atlas des Typs (Items.pak +0x04, 256 x 256), obere linke Ecke auf der Lage; ohne Flag
    // 0x40 x, y, Seite aus +0x2E..+0x30, mit 0x40 ein Raster aus Spalten x Zeilen, gedreht um die Lage
    // (openheilig formats/statics.gd-Kopf und OpenSacred docs/02 §6.1). Bildfolge: hier immer Bild 0.
    std::shared_ptr<const Image> atlas = textures_.get(type.mini_atlas);
    if (!atlas) return;
    const float fx = atlas->width / 256.0f, fy = atlas->height / 256.0f;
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
    // Ecken im Sprite-Rahmen, gedreht: (x cos + y sin, y cos - x sin), y nach unten.
    const float cs = std::cos(angle), sn = std::sin(angle);
    const float cx[4] = {0, w, 0, w}, cy[4] = {0, 0, h, h};
    RasterVertex v[4];
    for (int i = 0; i < 4; ++i) {
        const float rx = cx[i] * cs + cy[i] * sn, ry = cy[i] * cs - cx[i] * sn;
        v[i].x = sx(s.x + rx);
        v[i].y = sy(s.y + ry);
        v[i].u = (su + cx[i]) * fx;
        v[i].v = (sv + cy[i]) * fy;
    }
    RasterState st;
    st.texture = atlas.get();
    st.mode = RasterMode::TexAlpha;
    raster_strip(dst, v[0], v[1], v[2], v[3], st);
    ++stats_.miniatures;
}

void WorldRenderer::draw_shadow(Image& dst, const StaticObject& s, const StaticItemType& type) {
    // OpenSacred docs/re/drawing.md "The statics' shadows": Zelle c des Atlas SHADOW_TREE00 (16 x 16 Zellen),
    // Fuß (2 dx, 2 dy) von der Lage, oben bei 2 dy - s, unten bei 2 dy; Form 0 oben von 2 dx - s bis 2 dx + s,
    // sonst von 2 dx bis 2 dx + 2 s; unten immer 2 dx - s bis 2 dx + s. Weiß, Alpha 255 bei Tag.
    if (world_.shadow_atlas < 0 || type.shadow_size == 0) return;
    std::shared_ptr<const Image> atlas = textures_.get(uint32_t(world_.shadow_atlas));
    if (!atlas) return;
    const float cell_w = atlas->width / 16.0f, cell_h = atlas->height / 16.0f;
    const float u0 = float(type.shadow_cell % 16) * cell_w, v0 = float(type.shadow_cell / 16) * cell_h;
    const double fx = 2.0 * type.shadow_dx, fy = 2.0 * type.shadow_dy, sz = type.shadow_size;
    const double top_l = type.shadow_shape == 0 ? fx - sz : fx, top_r = type.shadow_shape == 0 ? fx + sz : fx + 2 * sz;
    RasterVertex tl, tr, bl, br;
    tl.x = sx(s.x + top_l);
    tr.x = sx(s.x + top_r);
    tl.y = tr.y = sy(s.y + fy - sz);
    bl.x = sx(s.x + fx - sz);
    br.x = sx(s.x + fx + sz);
    bl.y = br.y = sy(s.y + fy);
    tl.u = bl.u = u0;
    tr.u = br.u = u0 + cell_w;
    tl.v = tr.v = v0;
    bl.v = br.v = v0 + cell_h;
    RasterState st;
    st.texture = atlas.get();
    st.mode = RasterMode::TexAlpha;
    raster_strip(dst, tl, tr, bl, br, st);
    ++stats_.shadows;
}

void WorldRenderer::draw_entry(Image& dst, const Entry& e) {
    switch (e.kind) {
        case 8:
            if (draw_shadows) draw_shadow(dst, *e.object, *e.type);
            break;
        case 2:
            draw_miniature(dst, *e.object, *e.type);
            break;
        case 0x11:
            if (draw_shadows) draw_shadow(dst, *e.object, *e.type);
            draw_sprite(dst, *e.object, *e.type);
            break;
        default:
            draw_sprite(dst, *e.object, *e.type);
            break;
    }
}

void WorldRenderer::render(Image& dst, double cam_x, double cam_y, double time_s, double zoom) {
    ++frame_;
    const int loaded_before = stats_.sectors_loaded;
    stats_ = RenderStats{};
    stats_.sectors_loaded = loaded_before;
    cam_x_ = cam_x;
    cam_y_ = cam_y;
    zoom_ = zoom > 0.05 ? zoom : 0.05;
    half_w_ = dst.width / 2.0;
    half_h_ = dst.height / 2.0;
    std::fill(dst.pixels.begin(), dst.pixels.end(), background);

    const double x0 = cam_x - half_w_ / zoom_, x1 = cam_x + half_w_ / zoom_;
    const double y0 = cam_y - half_h_ / zoom_, y1 = cam_y + half_h_ / zoom_;
    // Zeilen d = cx + cy (Weltpixel Y = 24 d), Spalten k = cx - cy (X = 48 k).
    const int gd0 = floor_div(y0 - 24 - kHeightReach, 24), gd1 = ceil_div(y1 + 24 + kHeightReach, 24);
    const int gk0 = floor_div(x0 - 48, 48), gk1 = ceil_div(x1 + 48, 48);
    const int od0 = floor_div(y0 - kReachDown, 24), od1 = ceil_div(y1 + kReachUp, 24);
    const int ok0 = floor_div(x0 - kReachRight, 48), ok1 = ceil_div(x1 + kReachLeft, 48);
    const bool objects = draw_statics;
    const int d_lo = objects ? (std::min)(gd0, od0) : gd0, d_hi = objects ? (std::max)(gd1, od1) : gd1;
    const int k_lo = objects ? (std::min)(gk0, ok0) : gk0, k_hi = objects ? (std::max)(gk1, ok1) : gk1;

    std::vector<CellRef> floor_cells, liquid_cells;
    std::vector<Entry> lists[5], under_liquid;
    for (int d = d_lo; d <= d_hi; ++d) {
        const bool row_ground = d >= gd0 && d <= gd1, row_obj = objects && d >= od0 && d <= od1;
        // k = 2 cx - d liegt in [k_lo, k_hi]
        const int cx_lo = ceil_div(double(d + k_lo), 2.0), cx_hi = floor_div(double(d + k_hi), 2.0);
        for (int cx = cx_lo; cx <= cx_hi; ++cx) {
            const int cy = d - cx, k = cx - cy;
            const LoadedSector* owner = nullptr;
            const Cell* cell = cell_at(cx, cy, &owner);
            if (!cell) continue;
            const CellRef ref{cx, cy, owner, cell};
            if (row_ground && k >= gk0 && k <= gk1) {
                draw_ground(dst, ref);
                const size_t idx = size_t(cy % kSectorCells) * kSectorCells + size_t(cx % kSectorCells);
                if (owner->floor_start[idx] != owner->floor_start[idx + 1]) floor_cells.push_back(ref);
                if (cell->is_liquid()) liquid_cells.push_back(ref);
            }
            if (!row_obj || k < ok0 || k > ok1) continue;
            const size_t idx = size_t(cy % kSectorCells) * kSectorCells + size_t(cx % kSectorCells);
            for (uint32_t i = owner->static_start[idx]; i < owner->static_start[idx + 1]; ++i) {
                const StaticObject& s = owner->statics[i];
                const StaticItemType& type = world_.items.type(s.type);
                const int list = static_draw_list(s, type);
                if (list < 0) continue;
                if (static_shadow_in_list1(s, type)) lists[1].push_back({&s, &type, 8});
                if (!building_admits(ref, s, type)) continue;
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
                    under_liquid.push_back({&s, &type, kind});
                else
                    lists[list].push_back({&s, &type, kind});
            }
        }
    }
    stats_.list_counts[1] = int(lists[1].size());

    if (draw_floors) {
        for (const CellRef& ref : floor_cells) {
            const size_t idx = size_t(ref.cy % kSectorCells) * kSectorCells + size_t(ref.cx % kSectorCells);
            for (uint32_t i = ref.sector->floor_start[idx]; i < ref.sector->floor_start[idx + 1]; ++i)
                draw_floor(dst, ref, ref.sector->floors[i]);
        }
    }
    for (const Entry& e : under_liquid) draw_entry(dst, e);
    if (draw_liquids)
        for (const CellRef& ref : liquid_cells) draw_liquid(dst, ref, time_s);
    for (int l = 0; l < 5; ++l)
        for (const Entry& e : lists[l]) draw_entry(dst, e);
}

}  // namespace sacred
