#include "gfx/soft_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "core/log.h"
#include "gfx/viewport.h"
#include "platform/window.h"

namespace sacred {
namespace {

// Ecken auf 1/16 Pixel gerastert, Kantenfunktionen ganzzahlig: gemeinsame Kanten zweier Dreiecke werden
// exakt gleich ausgewertet, die Top-Left-Regel greift ohne Rundungsfehler.
constexpr int kSub = 16;

struct FixedPoint {
    int64_t x, y;
};

inline int64_t edge(const FixedPoint& a, const FixedPoint& b, int64_t px, int64_t py) {
    return (b.x - a.x) * (py - a.y) - (b.y - a.y) * (px - a.x);
}

// Obere Kante (waagrecht, Inneres darunter) oder linke Kante (Inneres rechts), bei positivem Umlauf.
inline bool top_left(const FixedPoint& a, const FixedPoint& b) {
    const int64_t dy = b.y - a.y, dx = b.x - a.x;
    return (dy == 0 && dx > 0) || dy < 0;
}

inline uint32_t channel(uint32_t c, int shift) {
    return (c >> shift) & 255u;
}

// Texelnummer in die Textur holen: am Rand festhalten oder wiederholen.
inline int address(int i, int size, bool wrap) {
    if (wrap) {
        i %= size;
        return i < 0 ? i + size : i;
    }
    return i < 0 ? 0 : (i >= size ? size - 1 : i);
}

inline uint32_t sample_point(const Image& img, float u, float v, bool wrap = false) {
    const int x = address(int(std::floor(u * float(img.width))), img.width, wrap);
    const int y = address(int(std::floor(v * float(img.height))), img.height, wrap);
    return img.at(x, y);
}

inline uint32_t sample_linear(const Image& img, float u, float v, bool wrap = false) {
    const float fx = u * float(img.width) - 0.5f, fy = v * float(img.height) - 0.5f;
    const float flx = std::floor(fx), fly = std::floor(fy);
    // Nie negativ; lround wäre in der Pixelschleife zu teuer.
    // NOLINTNEXTLINE(bugprone-incorrect-roundings)
    const int wx = int((fx - flx) * 256.0f + 0.5f), wy = int((fy - fly) * 256.0f + 0.5f);
    int x0 = int(flx), y0 = int(fly), x1 = x0 + 1, y1 = y0 + 1;
    x0 = address(x0, img.width, wrap);
    x1 = address(x1, img.width, wrap);
    y0 = address(y0, img.height, wrap);
    y1 = address(y1, img.height, wrap);
    const uint32_t c00 = img.at(x0, y0), c10 = img.at(x1, y0), c01 = img.at(x0, y1), c11 = img.at(x1, y1);
    uint32_t out = 0;
    for (int s = 0; s < 32; s += 8) {
        const uint32_t top = channel(c00, s) * uint32_t(256 - wx) + channel(c10, s) * uint32_t(wx);
        const uint32_t bot = channel(c01, s) * uint32_t(256 - wx) + channel(c11, s) * uint32_t(wx);
        const uint32_t val = (top * uint32_t(256 - wy) + bot * uint32_t(wy) + 32768u) >> 16;
        out |= (val > 255 ? 255u : val) << s;
    }
    return out;
}

}  // namespace

uint32_t modulate(uint32_t t, uint32_t c) {
    if (c == 0xffffffffu) return t;
    uint32_t out = 0;
    for (int s = 0; s < 32; s += 8) out |= ((channel(t, s) * channel(c, s) + 127u) / 255u) << s;
    return out;
}

uint32_t blend_pixel(uint32_t d, uint32_t s, BlendMode mode) {
    const uint32_t a = s >> 24;
    switch (mode) {
        case BlendMode::Opaque:
            return s | 0xff000000u;
        case BlendMode::Alpha: {
            if (a == 255) return s | 0xff000000u;
            if (a == 0) return d | 0xff000000u;
            uint32_t out = 0xff000000u;
            for (int sh = 0; sh < 24; sh += 8)
                out |= ((channel(s, sh) * a + channel(d, sh) * (255u - a) + 127u) / 255u) << sh;
            return out;
        }
        case BlendMode::Additive: {
            uint32_t out = 0xff000000u;
            for (int sh = 0; sh < 24; sh += 8) {
                const uint32_t v = channel(d, sh) + (channel(s, sh) * a + 127u) / 255u;
                out |= (v > 255 ? 255u : v) << sh;
            }
            return out;
        }
        case BlendMode::Multiply:
            return modulate(d, s) | 0xff000000u;
    }
    return s;
}

void quantize_4444(Image& img) {
    for (uint32_t& p : img.pixels) {
        uint32_t out = 0;
        for (int s = 0; s < 32; s += 8) out |= ((((p >> s) & 255u) * 15u + 127u) / 255u * 17u) << s;
        p = out;
    }
}

SoftRenderer::SoftRenderer(int width, int height) {
    display_.width = width;
    display_.height = height;
    display_.vsync = false;
    resize_target(width, height);
}

SoftRenderer::SoftRenderer(Window& window, const DisplaySettings& s) : window_(&window) {
    display_ = s;
    SoftRenderer::apply_display(s);
    resize_target(window.width(), window.height());
}

bool SoftRenderer::apply_display(const DisplaySettings& s) {
    DisplaySettings d = s;
    if (!window_) {
        d.mode = WindowMode::Windowed;
        display_ = d;
        resize_target(d.width, d.height);
        return true;
    }
    if (d.mode == WindowMode::Exclusive) {
        log_line("GDI: kein exklusiver Vollbildmodus, stattdessen randlos");
        d.mode = WindowMode::Borderless;
    }
    if (d.mode == WindowMode::Windowed)
        window_->set_windowed(d.width, d.height);
    else
        window_->set_borderless();
    if (d.vsync) d.vsync = false;  // GDI kennt keine Bildsynchronisation
    display_ = d;
    resize_target(window_->width(), window_->height());
    log_line("GDI: %s, %dx%d", window_mode_name(d.mode), target_.width, target_.height);
    return true;
}

void SoftRenderer::resize_target(int w, int h) {
    w = (std::max)(1, w);
    h = (std::max)(1, h);
    if (w == target_.width && h == target_.height) return;
    target_ = Image(w, h, 0xff000000u);
    depth_.assign(size_t(w) * size_t(h), 1.0f);
    clip_ = RectI{0, 0, w, h};
}

const SoftRenderer::Tex* SoftRenderer::tex(TextureId id) const {
    if (id == 0 || id > textures_.size() || !textures_[id - 1].used) return nullptr;
    return &textures_[id - 1];
}

TextureId SoftRenderer::create_texture(const Image& img, TexelFormat fmt) {
    if (img.empty()) return 0;
    Tex t;
    t.img = img;
    t.fmt = fmt;
    t.used = true;
    if (fmt == TexelFormat::Argb4444) quantize_4444(t.img);
    for (size_t i = 0; i < textures_.size(); ++i) {
        if (!textures_[i].used) {
            textures_[i] = std::move(t);
            return TextureId(i + 1);
        }
    }
    textures_.push_back(std::move(t));
    return TextureId(textures_.size());
}

bool SoftRenderer::update_texture(TextureId id, const Image& img) {
    if (!tex(id)) return false;
    Tex& t = textures_[id - 1];
    if (img.width != t.img.width || img.height != t.img.height) return false;
    t.img.pixels = img.pixels;
    if (t.fmt == TexelFormat::Argb4444) quantize_4444(t.img);
    return true;
}

void SoftRenderer::destroy_texture(TextureId id) {
    if (!tex(id)) return;
    textures_[id - 1] = Tex{};
}

bool SoftRenderer::texture_size(TextureId id, int& w, int& h) const {
    const Tex* t = tex(id);
    if (!t) return false;
    w = t->img.width;
    h = t->img.height;
    return true;
}

bool SoftRenderer::begin_frame(uint32_t clear_color) {
    if (window_) {
        if (window_->minimized()) return false;
        if (display_.mode == WindowMode::Windowed) {
            display_.width = window_->width();
            display_.height = window_->height();
        }
        resize_target(window_->width(), window_->height());
    }
    if (raster_) {
        std::fill(target_.pixels.begin(), target_.pixels.end(), clear_color | 0xff000000u);
        std::fill(depth_.begin(), depth_.end(), 1.0f);
    }
    clip_ = RectI{0, 0, target_.width, target_.height};
    filter_ = TextureFilter::Linear;
    alpha_test_ = false;
    wrap_ = false;
    return true;
}

bool SoftRenderer::update_texture_region(TextureId id, int x, int y, const Image& img) {
    if (!tex(id) || img.empty()) return false;
    Tex& t = textures_[id - 1];
    if (x < 0 || y < 0 || x + img.width > t.img.width || y + img.height > t.img.height) return false;
    Image part = img;
    if (t.fmt == TexelFormat::Argb4444) quantize_4444(part);
    for (int r = 0; r < img.height; ++r)
        std::memcpy(&t.img.pixels[size_t(y + r) * size_t(t.img.width) + size_t(x)],
                    &part.pixels[size_t(r) * size_t(img.width)], size_t(img.width) * 4);
    return true;
}

void SoftRenderer::end_frame(Image* capture) {
    if (capture) *capture = target_;
    if (window_ && raster_) {
        draw_overlay();
        window_->present(target_);
    }
}

void SoftRenderer::set_clip(const RectI* r) {
    const RectI full{0, 0, target_.width, target_.height};
    clip_ = r ? intersect(*r, full) : full;
}

void SoftRenderer::draw_sprite(TextureId id, const RectI& src, const RectF& dst, uint32_t color, BlendMode blend) {
    const Tex* t = tex(id);
    float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
    if (t) {
        const float tw = float(t->img.width), th = float(t->img.height);
        u0 = float(src.x) / tw;
        v0 = float(src.y) / th;
        u1 = float(src.x + src.w) / tw;
        v1 = float(src.y + src.h) / th;
    }
    Vertex2 q[4];
    q[0] = Vertex2{dst.x, dst.y, 0, u0, v0, 0, 0, color};
    q[1] = Vertex2{dst.x + dst.w, dst.y, 0, u1, v0, 0, 0, color};
    q[2] = Vertex2{dst.x + dst.w, dst.y + dst.h, 0, u1, v1, 0, 0, color};
    q[3] = Vertex2{dst.x, dst.y + dst.h, 0, u0, v1, 0, 0, color};
    triangle(q[0], q[1], q[2], t, nullptr, blend, DepthMode::Off);
    triangle(q[0], q[2], q[3], t, nullptr, blend, DepthMode::Off);
}

void SoftRenderer::draw_triangles(TextureId id, const Vertex* v, int count, BlendMode blend, DepthMode depth) {
    const Tex* t = tex(id);
    auto conv = [](const Vertex& s) { return Vertex2{s.x, s.y, s.z, s.u, s.v, 0, 0, s.color}; };
    for (int i = 0; i + 2 < count; i += 3)
        triangle(conv(v[i]), conv(v[i + 1]), conv(v[i + 2]), t, nullptr, blend, depth);
}

void SoftRenderer::draw_triangles_masked(TextureId id, TextureId mask_id, const Vertex2* v, int count, BlendMode blend,
                                         DepthMode depth) {
    const Tex* t = tex(id);
    const Tex* m = tex(mask_id);
    for (int i = 0; i + 2 < count; i += 3) triangle(v[i], v[i + 1], v[i + 2], t, m, blend, depth);
}

void SoftRenderer::triangle(const Vertex2& va, const Vertex2& vb0, const Vertex2& vc0, const Tex* t, const Tex* mask,
                            BlendMode blend, DepthMode depth) {
    if (!raster_) return;
    const Vertex2* pa = &va;
    const Vertex2* pb = &vb0;
    const Vertex2* pc = &vc0;
    FixedPoint a{std::llround(double(pa->x) * kSub), std::llround(double(pa->y) * kSub)};
    FixedPoint b{std::llround(double(pb->x) * kSub), std::llround(double(pb->y) * kSub)};
    FixedPoint c{std::llround(double(pc->x) * kSub), std::llround(double(pc->y) * kSub)};
    int64_t area = edge(a, b, c.x, c.y);
    if (area == 0) return;
    if (area < 0) {  // Umlauf umdrehen, keine Rückseitenentfernung
        std::swap(b, c);
        std::swap(pb, pc);
        area = -area;
    }
    // Pixel px ist innen, wenn seine Mitte px + 0,5 innen ist.
    const int64_t minx = (std::min)({a.x, b.x, c.x}), maxx = (std::max)({a.x, b.x, c.x});
    const int64_t miny = (std::min)({a.y, b.y, c.y}), maxy = (std::max)({a.y, b.y, c.y});
    // Erstes Pixel: kleinstes px mit px * 16 + 8 >= lo, letztes: größtes mit px * 16 + 8 <= hi.
    const auto floor_div = [](int64_t n) { return int(n >= 0 ? n / kSub : -((-n + kSub - 1) / kSub)); };
    int x0 = floor_div(minx - kSub / 2 + kSub - 1), x1 = floor_div(maxx - kSub / 2);
    int y0 = floor_div(miny - kSub / 2 + kSub - 1), y1 = floor_div(maxy - kSub / 2);
    x0 = (std::max)(x0, clip_.x);
    y0 = (std::max)(y0, clip_.y);
    x1 = (std::min)(x1, clip_.x + clip_.w - 1);
    y1 = (std::min)(y1, clip_.y + clip_.h - 1);
    if (x0 > x1 || y0 > y1) return;

    const bool tl0 = top_left(b, c), tl1 = top_left(c, a), tl2 = top_left(a, b);
    const int64_t step0 = -(c.y - b.y), step1 = -(a.y - c.y), step2 = -(b.y - a.y);
    const float inv_area = 1.0f / float(area);
    const bool flat_color = pa->color == pb->color && pa->color == pc->color;
    const float ca[4] = {float(channel(pa->color, 0)), float(channel(pa->color, 8)), float(channel(pa->color, 16)),
                         float(channel(pa->color, 24))};
    const float cb[4] = {float(channel(pb->color, 0)) - ca[0], float(channel(pb->color, 8)) - ca[1],
                         float(channel(pb->color, 16)) - ca[2], float(channel(pb->color, 24)) - ca[3]};
    const float cc[4] = {float(channel(pc->color, 0)) - ca[0], float(channel(pc->color, 8)) - ca[1],
                         float(channel(pc->color, 16)) - ca[2], float(channel(pc->color, 24)) - ca[3]};
    const bool linear = filter_ == TextureFilter::Linear;

    for (int py = y0; py <= y1; ++py) {
        const int64_t cy = int64_t(py) * kSub + kSub / 2;
        const int64_t cx0 = int64_t(x0) * kSub + kSub / 2;
        int64_t w0 = edge(b, c, cx0, cy), w1 = edge(c, a, cx0, cy), w2 = edge(a, b, cx0, cy);
        uint32_t* row = &target_.pixels[size_t(py) * size_t(target_.width)];
        float* zrow = &depth_[size_t(py) * size_t(target_.width)];
        for (int px = x0; px <= x1; ++px, w0 += step0 * kSub, w1 += step1 * kSub, w2 += step2 * kSub) {
            if (!((w0 > 0 || (w0 == 0 && tl0)) && (w1 > 0 || (w1 == 0 && tl1)) && (w2 > 0 || (w2 == 0 && tl2))))
                continue;
            const float l1 = float(w1) * inv_area, l2 = float(w2) * inv_area;
            float z = 0;
            if (depth != DepthMode::Off) {
                z = pa->z + l1 * (pb->z - pa->z) + l2 * (pc->z - pa->z);
                if (z > zrow[px] || (depth == DepthMode::Once && z == zrow[px])) continue;
            }
            uint32_t col = pa->color;
            if (!flat_color) {
                col = 0;
                for (int k = 0; k < 4; ++k) {
                    const float f = ca[k] + l1 * cb[k] + l2 * cc[k] + 0.5f;
                    col |= uint32_t(f < 0 ? 0 : (f > 255 ? 255 : int(f))) << (8 * k);
                }
            }
            uint32_t src = col;
            if (t) {
                const float u = pa->u + l1 * (pb->u - pa->u) + l2 * (pc->u - pa->u);
                const float v = pa->v + l1 * (pb->v - pa->v) + l2 * (pc->v - pa->v);
                src = modulate(linear ? sample_linear(t->img, u, v, wrap_) : sample_point(t->img, u, v, wrap_), col);
            }
            if (mask) {
                // Zweite Stufe: Alpha aus der Maske mal Alpha der ersten Stufe ohne Texel (Eckalpha).
                const float u2 = pa->u2 + l1 * (pb->u2 - pa->u2) + l2 * (pc->u2 - pa->u2);
                const float v2 = pa->v2 + l1 * (pb->v2 - pa->v2) + l2 * (pc->v2 - pa->v2);
                const uint32_t ma = (linear ? sample_linear(mask->img, u2, v2) : sample_point(mask->img, u2, v2)) >> 24;
                const uint32_t ca8 = col >> 24;
                const uint32_t mixed_a = ca8 == 255 ? ma : (ma * ca8 + 127u) / 255u;
                src = (src & 0xffffffu) | (mixed_a << 24);
            }
            if (alpha_test_ && (src >> 24) <= alpha_ref_) continue;
            if (depth == DepthMode::TestWrite || depth == DepthMode::Once) zrow[px] = z;
            row[px] = blend_pixel(row[px], src, blend);
        }
    }
}

void SoftRenderer::present_image(const Image& img) {
    if (!raster_) return;
    if (img.empty()) return;
    const RectI r = fit_letterbox(img.width, img.height, target_.width, target_.height);
    const RectI c = intersect(r, clip_);
    if (c.empty()) return;
    for (int y = c.y; y < c.y + c.h; ++y) {
        const int sy = int(int64_t(y - r.y) * img.height / r.h);
        uint32_t* row = &target_.pixels[size_t(y) * size_t(target_.width)];
        const uint32_t* srow = &img.pixels[size_t(sy) * size_t(img.width)];
        if (r.w == img.width) {
            for (int x = c.x; x < c.x + c.w; ++x) row[x] = srow[x - r.x] | 0xff000000u;
        } else {
            for (int x = c.x; x < c.x + c.w; ++x) row[x] = srow[int64_t(x - r.x) * img.width / r.w] | 0xff000000u;
        }
    }
}

std::unique_ptr<Renderer> create_gdi_renderer(Window& window, const DisplaySettings& s) {
    return std::unique_ptr<Renderer>(new SoftRenderer(window, s));
}

}  // namespace sacred
