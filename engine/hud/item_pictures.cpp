#include "hud/item_pictures.h"

#include <algorithm>
#include <cmath>
#include <exception>

#include "core/log.h"
#include "gamedata/gamedata.h"
#include "gfx/renderer.h"
#include "model/grn.h"
#include "model/mdl.h"
#include "model/render.h"

namespace sacred::hud {
namespace {

// Spaltenvektoren wie model/math3d.h: R = Rz(-c) Ry(b) Rx(a), zuerst um X (D3DXMatrixRotationX, dann Y, dann Z
// wie 0x434270 in OpenSacred docs/re/inventory.md "Drawing it").
struct Rot {
    float m[9];
    Vec3 apply(Vec3 p) const {
        return {m[0] * p.x + m[1] * p.y + m[2] * p.z, m[3] * p.x + m[4] * p.y + m[5] * p.z,
                m[6] * p.x + m[7] * p.y + m[8] * p.z};
    }
    Vec3 apply_t(Vec3 p) const {  // transponiert = invers
        return {m[0] * p.x + m[3] * p.y + m[6] * p.z, m[1] * p.x + m[4] * p.y + m[7] * p.z,
                m[2] * p.x + m[5] * p.y + m[8] * p.z};
    }
};

Rot mul(const Rot& a, const Rot& b) {
    Rot r{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            r.m[i * 3 + j] = a.m[i * 3] * b.m[j] + a.m[i * 3 + 1] * b.m[3 + j] + a.m[i * 3 + 2] * b.m[6 + j];
    return r;
}

Rot preview_rotation(float a, float b, float c) {
    const float ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b);
    const float cc = std::cos(-c), sc = std::sin(-c);
    const Rot rx{{1, 0, 0, 0, ca, -sa, 0, sa, ca}};
    const Rot ry{{cb, 0, sb, 0, 1, 0, -sb, 0, cb}};
    const Rot rz{{cc, -sc, 0, sc, cc, 0, 0, 0, 1}};
    return mul(rz, mul(ry, rx));
}

// Die Textur des Typs (Items.pak +0x08) ersetzt die des Modells in jedem Durchgang; nur ohne sie bleibt die des
// Modells (0x40F0A7 bis 0x40F0FA über 0x4262B0).
const Image* type_texture(TextureLookup& textures, const GameData& gd, uint32_t type) {
    const uint32_t t = gd.items[type].texture();
    return t ? textures.get_by_index(t) : nullptr;
}

}  // namespace

ItemPictures::ItemPictures(const ModelPak& models, TextureLookup& textures, const GameData& gd)
    : models_(models), textures_(textures), gd_(gd) {}

ItemPictures::~ItemPictures() = default;

bool ItemPictures::render(uint32_t type, int width, int height, Image& out) const {
    if (type >= gd_.items.size() || width <= 0 || height <= 0) return false;
    const std::string name = gd_.items[type].name();
    const int entry = name.empty() ? -1 : models_.find(name);
    if (entry < 0) return false;
    try {
        const MdlEntry& e = models_.entry(uint32_t(entry));
        const std::vector<uint8_t> data = models_.read_grn(uint32_t(entry));
        if (data.empty()) return false;
        ModelInstance inst(parse_grn(ByteView(data.data(), data.size())), e.scale[0]);
        inst.set_texture_override(type_texture(textures_, gd_, type));
        inst.update(0);
        Vec3 mn, mx;
        if (!inst.posed_bounds(&mn, &mx)) {
            mn = inst.bounds_min();
            mx = inst.bounds_max();
        }
        const WeaponRecord* w = gd_.weapons.find(type);
        const Rot rot = w ? preview_rotation(w->preview_rotation[0], w->preview_rotation[1], w->preview_rotation[2])
                          : preview_rotation(0, 0, 0);
        // Hülle des gedrehten Modells: Bildschirm waagerecht = X, senkrecht = Z, Blick entlang -Y.
        Vec3 rmn{1e30f, 1e30f, 1e30f}, rmx{-1e30f, -1e30f, -1e30f};
        for (int k = 0; k < 8; ++k) {
            const Vec3 p{(k & 1) ? mx.x : mn.x, (k & 2) ? mx.y : mn.y, (k & 4) ? mx.z : mn.z};
            const Vec3 q = rot.apply(p);
            rmn = Vec3{std::min(rmn.x, q.x), std::min(rmn.y, q.y), std::min(rmn.z, q.z)};
            rmx = Vec3{std::max(rmx.x, q.x), std::max(rmx.y, q.y), std::max(rmx.z, q.z)};
        }
        const Vec3 ext = rmx - rmn;
        const float size = std::max({ext.x, ext.y, ext.z, 1e-3f});
        const Vec3 center = (rmn + rmx) * 0.5f;
        const float dist = size * 60.0f;
        const float aspect = float(width) / float(height);
        // Rand von gut 8 % je Seite, damit das Modell nicht an die Zellkante stößt.
        const float half = std::max(ext.z * 0.5f, ext.x * 0.5f / aspect) * 1.18f;
        Camera cam;
        cam.eye = rot.apply_t(center + Vec3{0, dist, 0});
        cam.target = rot.apply_t(center);
        cam.up = rot.apply_t(Vec3{0, 0, 1});
        cam.fov_y = 2.0f * std::atan(half / dist);
        cam.near_z = std::max(0.01f, dist - size * 2.0f);
        RenderTarget rt(width, height);
        rt.clear(0x00000000u);
        DrawOptions opt;
        const DrawStats st = inst.draw(rt, cam, textures_, opt);
        if (st.pixels == 0) return false;
        // Rechtshändiger Rasterer, Blick von +Y: X zeigt nach links. Spiegeln gibt die Ansicht des Originals
        // (linkshändig, X nach rechts).
        out = Image(width, height);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) out.at(x, y) = rt.color.at(width - 1 - x, y);
        return true;
    } catch (const std::exception& ex) {
        log_line("Oberfläche: Bild für Typ %u (%s): %s", type, name.c_str(), ex.what());
        return false;
    }
}

bool ItemPictures::render_slot(uint32_t type, float px_per_unit, Image& out) const {
    if (type >= gd_.items.size() || px_per_unit <= 0) return false;
    const std::string name = gd_.items[type].name();
    const int entry = name.empty() ? -1 : models_.find(name);
    if (entry < 0) return false;
    try {
        const MdlEntry& e = models_.entry(uint32_t(entry));
        const std::vector<uint8_t> data = models_.read_grn(uint32_t(entry));
        if (data.empty()) return false;
        ModelInstance inst(parse_grn(ByteView(data.data(), data.size())), e.scale[0]);
        inst.set_texture_override(type_texture(textures_, gd_, type));
        inst.update(0);
        const WeaponRecord* w = gd_.weapons.find(type);
        // 0x434270: Maßstab +0x00, Drehungen, Verschiebung +0x10 (x) und +0x18 (z); Maßstab 0 lässt das Modell, wie es
        // ist.
        const bool turned = w && w->preview_scale != 0;
        // Der Rahmen der Modelle spiegelt die y-Achse der Dateien: die Drehungen um X und Z laufen fürs Bild
        // andersherum, und der Betrachter steht bei -Y (X nach rechts, ohne Spiegeln). Belegt am Schwert der Seraphim
        // im Orakel (Spitze oben).
        const Rot rot = turned
                            ? preview_rotation(-w->preview_rotation[0], w->preview_rotation[1], -w->preview_rotation[2])
                            : preview_rotation(0, 0, 0);
        const float scale = turned ? w->preview_scale : 1.0f;
        const float tx = turned ? w->preview_offset[0] : 0.0f, tz = turned ? w->preview_offset[2] : 0.0f;
        const int width = int(std::lround(float(kSlotWidth) * px_per_unit)),
                  height = int(std::lround(float(kSlotHeight) * px_per_unit));
        // Bildmitte = Ursprung. Gesucht ist der Punkt des gedrehten Modells, der in der Bildmitte liegt.
        const Vec3 center{-tx / scale, 0.0f, -tz / scale};
        const float half = float(kSlotHeight) * 0.5f / scale;
        const float dist = half * 60.0f;
        Camera cam;
        cam.eye = rot.apply_t(center - Vec3{0, dist, 0});
        cam.target = rot.apply_t(center);
        cam.up = rot.apply_t(Vec3{0, 0, 1});
        cam.fov_y = 2.0f * std::atan(half / dist);
        cam.near_z = std::max(0.01f, dist - half * 4.0f);
        RenderTarget rt(width, height);
        rt.clear(0x00000000u);
        DrawOptions opt;
        opt.lighting = false;  // Gegenstände der Oberfläche sind unbeleuchtet (0x40EFEC)
        if (inst.draw(rt, cam, textures_, opt).pixels == 0) return false;
        out = rt.color;
        return true;
    } catch (const std::exception& ex) {
        log_line("Oberfläche: Bild für Typ %u (%s): %s", type, name.c_str(), ex.what());
        return false;
    }
}

TextureId ItemPictures::keep(Renderer& r, Pictures& in, std::pair<uint32_t, int> key, const Image& img) {
    Picture p;
    if (!img.empty()) p.texture = r.create_texture(img);
    if (p.texture) p.bytes = img.pixels.size() * sizeof(uint32_t);
    p.used = clock_;
    bytes_ += p.bytes;
    in[key] = p;
    return p.texture;
}

TextureId ItemPictures::slot(Renderer& r, uint32_t type, float px_per_unit, int* budget) {
    const auto key = std::make_pair(type, int(std::lround(px_per_unit * 100.0f)));
    const auto it = slots_.find(key);
    if (it != slots_.end()) {
        it->second.used = clock_;
        return it->second.texture;
    }
    if (budget && *budget <= 0) return 0;
    if (budget) --*budget;
    Image img;
    if (!render_slot(type, px_per_unit, img)) img = Image();
    return keep(r, slots_, key, img);
}

TextureId ItemPictures::get(Renderer& r, uint32_t type, int cells_w, int cells_h, float cell_px, int* budget) {
    const int px = std::clamp(int(std::lround(cell_px)), 8, 96);
    const auto key = std::make_pair(type, px);
    const auto it = cache_.find(key);
    if (it != cache_.end()) {
        it->second.used = clock_;
        return it->second.texture;
    }
    if (budget && *budget <= 0) return 0;
    if (budget) --*budget;
    Image img;
    if (!render(type, std::max(1, cells_w) * px, std::max(1, cells_h) * px, img)) img = Image();
    return keep(r, cache_, key, img);
}

void ItemPictures::trim(Renderer& r, size_t budget_bytes) {
    ++clock_;
    while (bytes_ > budget_bytes) {
        Pictures* from = nullptr;
        Pictures::iterator oldest;
        for (Pictures* in : {&cache_, &slots_})
            for (auto it = in->begin(); it != in->end(); ++it)
                if (it->second.texture && (!from || it->second.used < oldest->second.used)) from = in, oldest = it;
        if (!from) return;
        r.destroy_texture(oldest->second.texture);
        bytes_ -= oldest->second.bytes;
        from->erase(oldest);
    }
}

void ItemPictures::clear(Renderer& r) {
    for (Pictures* in : {&cache_, &slots_}) {
        for (const auto& kv : *in)
            if (kv.second.texture) r.destroy_texture(kv.second.texture);
        in->clear();
    }
    bytes_ = 0;
}

}  // namespace sacred::hud
