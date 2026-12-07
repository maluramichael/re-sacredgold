#include "world/raster.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace sacred {
namespace {

inline int texel_index(float t, int size, bool wrap) {
    int i = int(t);  // schneller als std::floor, für negative Werte nachgezogen
    if (float(i) > t) --i;
    if (wrap) {
        i %= size;
        if (i < 0) i += size;
    } else {
        i = (std::max)(0, (std::min)(size - 1, i));
    }
    return i;
}

inline uint32_t sample(const Image& img, float u, float v, bool wrap) {
    return img.at(texel_index(u, img.width, wrap), texel_index(v, img.height, wrap));
}

inline uint32_t shade_rgb(uint32_t c, int s256) {
    if (s256 >= 256) return c & 0xFFFFFFu;
    const uint32_t r = ((c >> 16) & 255) * uint32_t(s256) >> 8;
    const uint32_t g = ((c >> 8) & 255) * uint32_t(s256) >> 8;
    const uint32_t b = (c & 255) * uint32_t(s256) >> 8;
    return (r << 16) | (g << 8) | b;
}

// Kante a->b ist eine obere oder linke Kante (bei Dreiecken im Uhrzeigersinn auf dem Bildschirm, y nach unten).
inline bool top_left(float ax, float ay, float bx, float by) {
    return (ay == by && bx > ax) || (by < ay);
}

}  // namespace

uint32_t blend_pixel(uint32_t d, uint32_t s, uint32_t a) {
    if (a >= 255) return 0xFF000000u | (s & 0xFFFFFFu);
    if (a == 0) return d;
    const uint32_t ia = 255 - a;
    // x / 255 für x <= 65025 ohne Division: (x + 1 + (x >> 8)) >> 8, mit 127 vorher gerundet.
    auto div255 = [](uint32_t x) { return (x + 1 + (x >> 8)) >> 8; };
    const uint32_t r = div255(((s >> 16) & 255) * a + ((d >> 16) & 255) * ia + 127);
    const uint32_t g = div255(((s >> 8) & 255) * a + ((d >> 8) & 255) * ia + 127);
    const uint32_t b = div255((s & 255) * a + (d & 255) * ia + 127);
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

void raster_triangle(Image& dst, const RasterVertex& a0, const RasterVertex& b0, const RasterVertex& c0,
                     const RasterState& st) {
    if (!st.texture || st.texture->empty()) return;
    if (st.mode == RasterMode::MaskAlpha && (!st.mask || st.mask->empty())) return;
    const RasterVertex* a = &a0;
    const RasterVertex* b = &b0;
    const RasterVertex* c = &c0;
    float area = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
    if (area == 0) return;
    if (area < 0) {  // auf Uhrzeigersinn bringen (y nach unten: positive Fläche)
        std::swap(b, c);
        area = -area;
    }
    const int minx = (std::max)(0, int(std::floor((std::min)({a->x, b->x, c->x}))));
    const int maxx = (std::min)(dst.width - 1, int(std::ceil((std::max)({a->x, b->x, c->x}))));
    const int miny = (std::max)(0, int(std::floor((std::min)({a->y, b->y, c->y}))));
    const int maxy = (std::min)(dst.height - 1, int(std::ceil((std::max)({a->y, b->y, c->y}))));
    if (minx > maxx || miny > maxy) return;

    // Kantenfunktionen w0 (Kante b->c, Gewicht von a), w1 (c->a, Gewicht von b), w2 (a->b, Gewicht von c).
    const float e0x = b->y - c->y, e0y = c->x - b->x;
    const float e1x = c->y - a->y, e1y = a->x - c->x;
    const float e2x = a->y - b->y, e2y = b->x - a->x;
    const bool tl0 = top_left(b->x, b->y, c->x, c->y);
    const bool tl1 = top_left(c->x, c->y, a->x, a->y);
    const bool tl2 = top_left(a->x, a->y, b->x, b->y);
    const float inv = 1.0f / area;

    // Merkmale linear über das Dreieck: Wert = (Aa w0 + Ab w1 + Ac w2) / Fläche, Schritt je Pixel in x konstant.
    struct Attr {
        float da, db, dc, step;
    };
    auto make = [&](float va, float vb, float vc) { return Attr{va, vb, vc, (va * e0x + vb * e1x + vc * e2x) * inv}; };
    const Attr au = make(a->u, b->u, c->u), av = make(a->v, b->v, c->v), as = make(a->shade, b->shade, c->shade);
    const Attr aa = make(a->alpha, b->alpha, c->alpha), au2 = make(a->u2, b->u2, c->u2),
               av2 = make(a->v2, b->v2, c->v2);
    auto at = [&](const Attr& t, float w0, float w1, float w2) { return (t.da * w0 + t.db * w1 + t.dc * w2) * inv; };

    const Image& tex = *st.texture;
    const Image* mask = st.mask;
    const float ex[3] = {e0x, e1x, e2x};
    for (int y = miny; y <= maxy; ++y) {
        const float py = float(y) + 0.5f;
        const float px0 = float(minx) + 0.5f;
        const float w00 = (px0 - b->x) * e0x + (py - b->y) * e0y;
        const float w10 = (px0 - c->x) * e1x + (py - c->y) * e1y;
        const float w20 = (px0 - a->x) * e2x + (py - a->y) * e2y;
        // Spanne der Zeile aus den drei Kanten, einen Pixel weiter; die Tests unten entscheiden genau.
        int xl = minx, xr = maxx;
        const float w_start[3] = {w00, w10, w20};
        bool empty = false;
        for (int i = 0; i < 3; ++i) {
            // Grenzen in float auf den Rahmen halten, bevor sie zu int werden (fast waagrechte Kanten).
            const float lim = float(maxx - minx + 2);
            if (ex[i] > 0) {
                const float d = (std::min)(lim, (std::max)(-1.0f, std::floor(-w_start[i] / ex[i])));
                xl = (std::max)(xl, minx + int(d) - 1);
            } else if (ex[i] < 0) {
                const float d = (std::min)(lim, (std::max)(-2.0f, std::ceil(w_start[i] / -ex[i])));
                xr = (std::min)(xr, minx + int(d) + 1);
            } else if (w_start[i] < 0) {
                empty = true;
            }
        }
        if (empty || xl > xr) continue;
        const float skip = float(xl - minx);
        float w0 = w00 + e0x * skip, w1 = w10 + e1x * skip, w2 = w20 + e2x * skip;
        float u = at(au, w0, w1, w2), v = at(av, w0, w1, w2), sh = at(as, w0, w1, w2), al = at(aa, w0, w1, w2);
        float u2 = at(au2, w0, w1, w2), v2 = at(av2, w0, w1, w2);
        uint32_t* row = &dst.pixels[size_t(y) * size_t(dst.width)];
        for (int x = xl; x <= xr; ++x, w0 += e0x, w1 += e1x, w2 += e2x, u += au.step, v += av.step, sh += as.step,
                 al += aa.step, u2 += au2.step, v2 += av2.step) {
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            if ((w0 == 0 && !tl0) || (w1 == 0 && !tl1) || (w2 == 0 && !tl2)) continue;
            uint32_t& out = row[x];
            switch (st.mode) {
                case RasterMode::Opaque:
                    out = 0xFF000000u | shade_rgb(sample(tex, u, v, st.wrap), int(sh * 256.0f + 0.5f));
                    break;
                case RasterMode::TexAlpha:
                case RasterMode::TexAlphaTest: {
                    const uint32_t t = sample(tex, u, v, st.wrap);
                    const uint32_t ta = t >> 24;
                    if (ta == 0 || (st.mode == RasterMode::TexAlphaTest && ta <= 0x40)) break;
                    out = blend_pixel(out, shade_rgb(t, int(sh * 256.0f + 0.5f)), uint32_t(float(ta) * al + 0.5f));
                    break;
                }
                case RasterMode::MaskAlpha: {
                    const uint32_t ma = sample(*mask, u2, v2, st.wrap) >> 24;  // Maske zuerst: oft ganz durchsichtig
                    if (ma == 0) break;
                    out = blend_pixel(out, shade_rgb(sample(tex, u, v, st.wrap), int(sh * 256.0f + 0.5f)), ma);
                    break;
                }
            }
        }
    }
}

}  // namespace sacred
