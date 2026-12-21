#include "model/raster.h"

#include <algorithm>
#include <cmath>

namespace sacred {

void RenderTarget::resize(int w, int h) {
    color = Image(w, h);
    depth.assign(size_t(w) * size_t(h), 0.0f);
}

void RenderTarget::clear(uint32_t c) {
    std::fill(color.pixels.begin(), color.pixels.end(), c);
    std::fill(depth.begin(), depth.end(), 0.0f);
}

void RenderTarget::clear_rows(uint32_t c, int start, int step) {
    const size_t w = size_t(color.width);
    for (int y = start; y < color.height; y += (std::max)(1, step)) {
        std::fill(color.pixels.begin() + ptrdiff_t(size_t(y) * w), color.pixels.begin() + ptrdiff_t(size_t(y + 1) * w),
                  c);
        std::fill(depth.begin() + ptrdiff_t(size_t(y) * w), depth.begin() + ptrdiff_t(size_t(y + 1) * w), 0.0f);
    }
}

void RenderTarget::clear_gradient(uint32_t top, uint32_t bottom) {
    for (int y = 0; y < color.height; ++y) {
        const float f = color.height > 1 ? float(y) / float(color.height - 1) : 0.0f;
        uint32_t c = 0xff000000u;
        for (int sh = 0; sh < 24; sh += 8) {
            const float a = float((top >> sh) & 255), b = float((bottom >> sh) & 255);
            c |= round_u8(a + (b - a) * f) << sh;
        }
        std::fill(color.pixels.begin() + ptrdiff_t(y) * color.width,
                  color.pixels.begin() + ptrdiff_t(y + 1) * color.width, c);
    }
    std::fill(depth.begin(), depth.end(), 0.0f);
}

namespace {

struct ScreenVertex {
    float x, y, iw, u, v;
    Vec3 l;  // u, v, l bereits mit 1/w multipliziert
};

inline uint32_t texel(const Image& img, int x, int y) {
    if (unsigned(x) < unsigned(img.width) && unsigned(y) < unsigned(img.height))
        return img.pixels[size_t(y) * size_t(img.width) + size_t(x)];  // Normalfall ohne Modulo
    x %= img.width;
    y %= img.height;
    if (x < 0) x += img.width;
    if (y < 0) y += img.height;
    return img.pixels[size_t(y) * size_t(img.width) + size_t(x)];
}

// Abrunden ohne Aufruf von floor() (ohne SSE4.1 geht der in die Laufzeit und ist je Pixel mehrmals zu teuer).
inline int floor_i(float f) {
    const int i = int(f);
    return float(i) > f ? i - 1 : i;
}

inline int ceil_i(float f) {
    const int i = int(f);
    return float(i) < f ? i + 1 : i;
}

// Bildschirmkoordinaten weit außerhalb (Ecken kurz vor der Nahebene) sind für den Zeilenbereich gleich weit weg.
inline float clamp_px(float f) {
    return f < -1e7f ? -1e7f : (f > 1e7f ? 1e7f : f);
}

uint32_t sample(const Image& img, float u, float v, bool bilinear) {
    if (!bilinear) return texel(img, floor_i(u * float(img.width)), floor_i(v * float(img.height)));
    const float fx = u * float(img.width) - 0.5f, fy = v * float(img.height) - 0.5f;
    const int x0 = floor_i(fx), y0 = floor_i(fy);
    const float ax = fx - float(x0), ay = fy - float(y0);
    const uint32_t c00 = texel(img, x0, y0), c10 = texel(img, x0 + 1, y0);
    const uint32_t c01 = texel(img, x0, y0 + 1), c11 = texel(img, x0 + 1, y0 + 1);
    uint32_t out = 0;
    for (int sh = 0; sh < 32; sh += 8) {
        const float top = float((c00 >> sh) & 255) * (1 - ax) + float((c10 >> sh) & 255) * ax;
        const float bot = float((c01 >> sh) & 255) * (1 - ax) + float((c11 >> sh) & 255) * ax;
        out |= round_u8(top * (1 - ay) + bot * ay) << sh;
    }
    return out;
}

}  // namespace

uint32_t sample_wrapped(const Image& img, float u, float v) {
    return sample(img, u, v, true);
}

namespace {

ScreenVertex project(const RenderTarget& rt, const ModelRasterState& st, const ModelVertex& v) {
    const float w = -v.view.z;
    const float iw = 1.0f / w;
    ScreenVertex s;
    s.x = (st.focal_x * v.view.x * iw * 0.5f + 0.5f) * float(rt.color.width);
    s.y = (0.5f - st.focal_y * v.view.y * iw * 0.5f) * float(rt.color.height);
    s.iw = iw;
    s.u = v.u * iw;
    s.v = v.v * iw;
    s.l = v.light * iw;
    return s;
}

ModelVertex lerp(const ModelVertex& a, const ModelVertex& b, float f) {
    ModelVertex r;
    r.view = a.view + (b.view - a.view) * f;
    r.u = a.u + (b.u - a.u) * f;
    r.v = a.v + (b.v - a.v) * f;
    r.light = a.light + (b.light - a.light) * f;
    return r;
}

uint32_t fill(RenderTarget& rt, const ModelRasterState& st, const ScreenVertex& a, const ScreenVertex& b,
              const ScreenVertex& c) {
    const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (std::fabs(area) < 1e-8f || (st.cull_back && area > 0)) return 0;
    const float inv_area = 1.0f / area;
    const int W = rt.color.width, H = rt.color.height;
    const int x0 = (std::max)(0, floor_i(clamp_px((std::min)((std::min)(a.x, b.x), c.x))));
    const int x1 = (std::min)(W - 1, ceil_i(clamp_px((std::max)((std::max)(a.x, b.x), c.x))));
    const int y0 = (std::max)(0, floor_i(clamp_px((std::min)((std::min)(a.y, b.y), c.y))));
    const int y1 = (std::min)(H - 1, ceil_i(clamp_px((std::max)((std::max)(a.y, b.y), c.y))));
    // Je Zeile sind w0, w1, w2 linear in px: daraus das Stück der Zeile, in dem alle drei >= 0 sein können
    // (mit zwei Pixeln Rand gegen Rundung), statt die ganze Bounding-Box je Pixel zu prüfen. Der Pixeltest bleibt.
    const float k0 = -(c.y - b.y) * inv_area, k1 = -(a.y - c.y) * inv_area, k2 = -(k0 + k1);
    uint32_t drawn = 0;
    const int step = (std::max)(1, st.row_step);
    const int first = y0 + (((st.row_start - y0) % step) + step) % step;
    for (int y = first; y <= y1; y += step) {
        const float py = float(y) + 0.5f;
        const float m0 = ((c.x - b.x) * (py - b.y) + (c.y - b.y) * b.x) * inv_area;
        const float m1 = ((a.x - c.x) * (py - c.y) + (a.y - c.y) * c.x) * inv_area;
        const float ms[3] = {m0, m1, 1.0f - m0 - m1}, ks[3] = {k0, k1, k2};
        float lo = float(x0), hi = float(x1);
        for (int e = 0; e < 3; ++e) {
            if (std::fabs(ks[e]) < 1e-12f) continue;
            const float edge = -ms[e] / ks[e] - 0.5f;  // Pixelmitte bei x + 0,5
            if (ks[e] > 0) {
                if (edge - 2.0f > lo) lo = (std::min)(edge - 2.0f, float(x1) + 1.0f);
            } else if (edge + 2.0f < hi) {
                hi = (std::max)(edge + 2.0f, float(x0) - 1.0f);
            }
        }
        const int xs = int(std::floor(lo)), xe = int(std::ceil(hi));
        for (int x = xs; x <= xe; ++x) {
            const float px = float(x) + 0.5f;
            const float w0 = ((c.x - b.x) * (py - b.y) - (c.y - b.y) * (px - b.x)) * inv_area;
            const float w1 = ((a.x - c.x) * (py - c.y) - (a.y - c.y) * (px - c.x)) * inv_area;
            const float w2 = 1.0f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            const float iw = w0 * a.iw + w1 * b.iw + w2 * c.iw;
            const size_t idx = size_t(y) * size_t(W) + size_t(x);
            if (iw <= rt.depth[idx]) continue;
            const float wv = 1.0f / iw;
            const Vec3 light = (a.l * w0 + b.l * w1 + c.l * w2) * wv;
            uint32_t col = st.flat_color;
            if (st.texture && !st.texture->empty()) {
                const float u = (w0 * a.u + w1 * b.u + w2 * c.u) * wv;
                const float v = (w0 * a.v + w1 * b.v + w2 * c.v) * wv;
                col = sample(*st.texture, u, v, st.bilinear);
            }
            const uint32_t alpha = col >> 24;
            if (st.alpha_test && alpha <= st.alpha_ref) continue;
            auto lit = [](uint32_t c8, float l) { return uint32_t(int(float(c8 & 255) * std::clamp(l, 0.0f, 1.0f))); };
            const uint32_t r = lit(col >> 16, light.x), g = lit(col >> 8, light.y), bl = lit(col, light.z);
            uint32_t& dst = rt.color.pixels[idx];
            if (alpha >= 255) {
                dst = 0xff000000u | r << 16 | g << 8 | bl;
            } else {
                const uint32_t ia = 255 - alpha;
                const uint32_t dr = (dst >> 16) & 255, dg = (dst >> 8) & 255, db = dst & 255;
                dst = 0xff000000u | ((r * alpha + dr * ia) / 255) << 16 | ((g * alpha + dg * ia) / 255) << 8 |
                      ((bl * alpha + db * ia) / 255);
            }
            if (st.depth_write) rt.depth[idx] = iw;
            ++drawn;
        }
    }
    return drawn;
}

}  // namespace

uint32_t draw_triangle(RenderTarget& rt, const ModelRasterState& st, const ModelVertex& a, const ModelVertex& b,
                       const ModelVertex& c) {
    if (rt.color.empty()) return 0;
    // Schnitt an der Nahebene -z >= near (Sutherland-Hodgman, höchstens vier Ecken).
    const ModelVertex in[3] = {a, b, c};
    ModelVertex poly[4];
    int n = 0;
    for (int i = 0; i < 3; ++i) {
        const ModelVertex& p = in[i];
        const ModelVertex& q = in[(i + 1) % 3];
        const float dp = -p.view.z - st.near_z, dq = -q.view.z - st.near_z;
        if (dp >= 0) poly[n++] = p;
        if ((dp >= 0) != (dq >= 0) && n < 4) poly[n++] = lerp(p, q, dp / (dp - dq));
    }
    if (n < 3) return 0;
    ScreenVertex s[4];
    for (int i = 0; i < n; ++i) s[i] = project(rt, st, poly[i]);
    uint32_t drawn = fill(rt, st, s[0], s[1], s[2]);
    if (n == 4) drawn += fill(rt, st, s[0], s[2], s[3]);
    return drawn;
}

void draw_line(RenderTarget& rt, const ModelRasterState& st, Vec3 a, Vec3 b, uint32_t color) {
    if (-a.z < st.near_z || -b.z < st.near_z) return;
    ModelVertex va, vb;
    va.view = a;
    vb.view = b;
    const ScreenVertex sa = project(rt, st, va), sb = project(rt, st, vb);
    const float dx = sb.x - sa.x, dy = sb.y - sa.y;
    const int steps = (std::max)(1, int((std::max)(std::fabs(dx), std::fabs(dy))));
    if (steps > 8192) return;
    for (int i = 0; i <= steps; ++i) {
        const float f = float(i) / float(steps);
        const int x = int(sa.x + dx * f), y = int(sa.y + dy * f);
        if (x < 0 || y < 0 || x >= rt.color.width || y >= rt.color.height) continue;
        const float iw = sa.iw + (sb.iw - sa.iw) * f;
        const size_t idx = size_t(y) * size_t(rt.color.width) + size_t(x);
        if (iw * 1.001f < rt.depth[idx]) continue;
        rt.color.pixels[idx] = color;
    }
}

}  // namespace sacred
