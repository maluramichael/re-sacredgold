#include "ui/menu_fx.h"

#include <cmath>
#include <vector>

#include "gfx/renderer.h"
#include "ui/ui.h"

namespace sacred {

void menu_fx_shift_base(double t, double* du, double* dv) {
    *du = std::sin(t * 0.024);  // 0x754A68 bis 0x754AF5
    *dv = std::sin(t * 0.032);
}

void menu_fx_shift_glow(double t, double* du, double* dv) {
    *du = std::sin(t * 0.033);  // 0x754AF8 bis 0x754B85
    *dv = std::sin(t * 0.058);
}

uint32_t sample_wrap(const Image& tex, double u, double v) {
    // Texelmitten bei (i + 0,5) / Breite, wie D3D; Wiederholung (WRAP, vermutet) und bilineare Filterung.
    const double fx = u * tex.width - 0.5, fy = v * tex.height - 0.5;
    const double x0f = std::floor(fx), y0f = std::floor(fy);
    const double ax = fx - x0f, ay = fy - y0f;
    auto wrap = [](long long i, int n) { return int(((i % n) + n) % n); };
    const int x0 = wrap((long long)x0f, tex.width), x1 = wrap((long long)x0f + 1, tex.width);
    const int y0 = wrap((long long)y0f, tex.height), y1 = wrap((long long)y0f + 1, tex.height);
    const uint32_t c00 = tex.at(x0, y0), c10 = tex.at(x1, y0), c01 = tex.at(x0, y1), c11 = tex.at(x1, y1);
    uint32_t out = 0;
    for (int sh = 0; sh < 32; sh += 8) {
        const double top = ((c00 >> sh) & 0xff) * (1 - ax) + ((c10 >> sh) & 0xff) * ax;
        const double bot = ((c01 >> sh) & 0xff) * (1 - ax) + ((c11 >> sh) & 0xff) * ax;
        const int v8 = int(top * (1 - ay) + bot * ay + 0.5);
        out |= uint32_t(v8 > 255 ? 255 : v8) << sh;
    }
    return out;
}

Image menu_fx_layer(const Image& mask, int ox, int oy, const UiScale& us, const Image& tex, double du, double dv) {
    Image out(mask.width, mask.height, 0);
    for (int y = 0; y < mask.height; ++y)
        for (int x = 0; x < mask.width; ++x) {
            const uint32_t a = mask.at(x, y) & 0xff000000u;
            if (!a) continue;
            // Mitte des Bildschirmpixels in virtuelle Koordinaten (Original: Bildschirmpixel bei 1024 x 768).
            const double vx = (double(ox + x) + 0.5 - us.off_x) / us.scale;
            const double vy = (double(oy + y) + 0.5 - us.off_y) / us.scale;
            out.at(x, y) = a | (sample_wrap(tex, vx / 512.0 + du, vy / 512.0 + dv) & 0x00ffffffu);
        }
    return out;
}

void MenuFx::set_images(Image base06, Image glow01, Image glow02) {
    base_ = std::move(base06);
    glow1_ = std::move(glow01);
    glow2_ = std::move(glow02);
}

void MenuFx::drop(Renderer& r) {
    for (auto& kv : slots_)
        for (TextureId& t : kv.second.tex)
            if (t) r.destroy_texture(t), t = 0;
    slots_.clear();
}

namespace {

TextureId upload(Renderer& r, TextureId& id, const Image& img, int& w, int& h) {
    if (id && (w != img.width || h != img.height)) {
        r.destroy_texture(id);
        id = 0;
    }
    if (!id || !r.update_texture(id, img)) id = r.create_texture(img);
    w = img.width;
    h = img.height;
    return id;
}

}  // namespace

bool MenuFx::draw(Ui& ui, int key, const std::string& text, const TextStyle& st, float vx, float vbaseline, double t,
                  float glow, float alpha) {
    Renderer* r = ui.renderer();
    if (!r || !ready()) return false;
    const UiScale& us = ui.scale();
    const uint32_t a8 = uint32_t((alpha < 0 ? 0 : (alpha > 1 ? 1 : alpha)) * 255.0f + 0.5f);
    TextStyle plain = st;
    plain.color_bottom = 0;
    plain.outline = 0;
    // 1. Schatten (0x754A3C): Rechteck um (+4, +2), 0xA0000000.
    TextStyle shadow = plain;
    shadow.color = 0xa0000000u;
    ui.text(text, shadow, vx + 4, vbaseline + 2, TextAlign::Center, alpha);

    const RectF p = us.place(RectF{vx, vbaseline, 0, 0});
    const float baseline = std::floor(p.y + 0.5f);
    int ox = 0, oy = 0;
    const Image mask = ui.painter().mask(text, plain, us.scale, p.x, baseline, TextAlign::Center, &ox, &oy);
    if (mask.empty()) return true;
    Slot& s = slots_[key];
    double bu, bv, gu, gv;
    menu_fx_shift_base(t, &bu, &bv);
    menu_fx_shift_glow(t, &gu, &gv);
    const uint32_t vc = (a8 << 24) | 0x00ffffffu;
    const RectF at{float(ox), float(oy), float(mask.width), float(mask.height)};
    const RectI src{0, 0, mask.width, mask.height};
    // 2. Grundschrift, Alpha-Mischung.
    int w = s.w, h = s.h;
    TextureId t0 = upload(*r, s.tex[0], menu_fx_layer(mask, ox, oy, us, base_, bu, bv), w, h);
    if (t0) r->draw_sprite(t0, src, at, vc, BlendMode::Alpha);
    // 3. Schimmer, additiv.
    TextureId t1 = upload(*r, s.tex[1], menu_fx_layer(mask, ox, oy, us, glow1_, gu, gv), w, h);
    if (t1) r->draw_sprite(t1, src, at, vc, BlendMode::Additive);
    s.w = w;
    s.h = h;
    // 4. Halo unter der Maus: 36 Kopien, je an ihrer eigenen Stelle der Textur (UV in Bildschirmkoordinaten), alle
    // additiv. Da nur addiert wird, ist ihre Summe als ein additives Bild gleich (Begrenzung auf 255 am Ende).
    const int gray = int(glow * 16.0f);
    if (gray > 0) {
        static const int kOff[6] = {-5, -3, -1, 1, 3, 5};
        const int m = int(std::floor(5.0f * us.scale + 0.5f));
        Image sum(mask.width + 2 * m, mask.height + 2 * m, 0);
        std::vector<uint32_t> acc(size_t(sum.width) * size_t(sum.height) * 3, 0);
        for (int dy : kOff)
            for (int dx : kOff) {
                const int sx = int(std::floor(float(dx) * us.scale + 0.5f)),
                          sy = int(std::floor(float(dy) * us.scale + 0.5f));
                const Image layer = menu_fx_layer(mask, ox + sx, oy + sy, us, glow2_, gu, gv);
                for (int y = 0; y < layer.height; ++y)
                    for (int x = 0; x < layer.width; ++x) {
                        const uint32_t c = layer.at(x, y), al = (c >> 24) * a8 / 255;
                        if (!al) continue;
                        uint32_t* d = &acc[(size_t(y + m + sy) * size_t(sum.width) + size_t(x + m + sx)) * 3];
                        for (int k = 0; k < 3; ++k)
                            d[k] += ((c >> (16 - 8 * k)) & 0xff) * uint32_t(gray) / 255 * al / 255;
                    }
            }
        for (size_t i = 0; i < sum.pixels.size(); ++i) {
            uint32_t px = 0xff000000u;
            for (int k = 0; k < 3; ++k) px |= (acc[i * 3 + k] > 255 ? 255u : acc[i * 3 + k]) << (16 - 8 * k);
            sum.pixels[i] = px;
        }
        int gw = 0, gh = 0;
        TextureId t2 = upload(*r, s.tex[2], sum, gw, gh);
        if (t2)
            r->draw_sprite(t2, RectI{0, 0, sum.width, sum.height},
                           RectF{at.x - float(m), at.y - float(m), float(sum.width), float(sum.height)}, 0xffffffffu,
                           BlendMode::Additive);
    }
    return true;
}

}  // namespace sacred
