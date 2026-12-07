#include "ui/text.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "gfx/renderer.h"

namespace sacred {
namespace {

uint32_t scale_alpha(uint32_t c, float a) {
    if (a >= 1.0f) return c;
    const uint32_t al = uint32_t(float(c >> 24) * (a < 0 ? 0 : a) + 0.5f);
    return (al > 255 ? 255u : al) << 24 | (c & 0x00ffffffu);
}

uint32_t lerp_color(uint32_t a, uint32_t b, float t) {
    t = t < 0 ? 0 : (t > 1 ? 1 : t);
    uint32_t out = 0;
    for (int s = 0; s < 32; s += 8) {
        const float ca = float((a >> s) & 255), cb = float((b >> s) & 255);
        out |= uint32_t(ca + (cb - ca) * t + 0.5f) << s;
    }
    return out;
}

// Farbmarke "<colorw=AARRGGBB>" ab s[i] == '<': gibt die Farbe (oder 0) und setzt i hinter die Marke.
uint32_t parse_tag(const std::string& s, size_t& i) {
    const size_t end = s.find('>', i);
    if (end == std::string::npos) {
        i = s.size();
        return 0;
    }
    const std::string tag = s.substr(i + 1, end - i - 1);
    i = end + 1;
    const size_t eq = tag.find('=');
    if (eq == std::string::npos || tag.compare(0, 5, "color") != 0) return 0;
    return uint32_t(std::strtoul(tag.c_str() + eq + 1, nullptr, 16));
}

}  // namespace

std::string strip_tags(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        if (s[i] == '<') {
            parse_tag(s, i);
            continue;
        }
        out += s[i++];
    }
    return out;
}

GlyphFont& TextPainter::font(const TextStyle& st, float scale) {
    int px = int(std::lround(st.size * scale));
    if (px < 4) px = 4;
    return fonts_.get(st.face, px);
}

float TextPainter::word_width(GlyphFont& f, const std::string& w, float spacing) {
    float x = 0;
    for (size_t i = 0; i < w.size();) {
        const uint32_t cp = next_codepoint(w, i);
        if (cp == ' ') {
            x += float(f.space_width()) + spacing;
            continue;
        }
        x += float(f.glyph(cp).advance) + spacing;
    }
    return x;
}

float TextPainter::width(const std::string& utf8, const TextStyle& st, float scale) {
    GlyphFont& f = font(st, scale);
    return word_width(f, st.literal ? utf8 : strip_tags(utf8), st.letter_spacing * scale);
}

void TextPainter::draw_run(Renderer& r, GlyphFont& f, const std::string& s, const TextStyle& st, uint32_t color,
                           uint32_t color_bottom, float x, float baseline, float spacing, float dx, float dy) {
    float pen = x;
    const float top = baseline - float(f.cap_height());
    for (size_t i = 0; i < s.size();) {
        const uint32_t cp = next_codepoint(s, i);
        if (cp == ' ') {
            pen += float(f.space_width()) + spacing;
            continue;
        }
        const Glyph& g = f.glyph(cp);
        if (g.page >= 0) {
            const TextureId tex = f.texture(r, g.page);
            // Auf ganze Pixel gesetzt: die Glyphen sind in Zielgröße gerastert und bleiben so scharf.
            const float gx = std::floor(pen + float(g.off_x) + dx + 0.5f);
            const float gy = std::floor(baseline + float(g.off_y) + dy + 0.5f);
            if (!color_bottom) {
                r.draw_sprite(tex, g.src, RectF{gx, gy, float(g.src.w), float(g.src.h)}, color, BlendMode::Alpha);
            } else {
                const float h = float(f.cap_height() > 0 ? f.cap_height() : 1);
                const uint32_t ct = lerp_color(color, color_bottom, (gy - dy - top) / h);
                const uint32_t cb = lerp_color(color, color_bottom, (gy - dy + float(g.src.h) - top) / h);
                const float inv = 1.0f / 1024.0f;
                const float u0 = float(g.src.x) * inv, v0 = float(g.src.y) * inv;
                const float u1 = float(g.src.x + g.src.w) * inv, v1 = float(g.src.y + g.src.h) * inv;
                Vertex q[6];
                auto set = [](Vertex& v, float px, float py, float u, float vv, uint32_t c) {
                    v.x = px;
                    v.y = py;
                    v.z = 0;
                    v.u = u;
                    v.v = vv;
                    v.color = c;
                };
                const float x1 = gx + float(g.src.w), y1 = gy + float(g.src.h);
                set(q[0], gx, gy, u0, v0, ct);
                set(q[1], x1, gy, u1, v0, ct);
                set(q[2], x1, y1, u1, v1, cb);
                q[3] = q[0];
                q[4] = q[2];
                set(q[5], gx, y1, u0, v1, cb);
                r.draw_triangles(tex, q, 6, BlendMode::Alpha, DepthMode::Off);
            }
        }
        pen += float(g.advance) + spacing;
    }
    (void)st;
}

void TextPainter::draw(Renderer* r, const std::string& utf8, const TextStyle& st, float scale, float x, float baseline,
                       TextAlign align, float alpha) {
    if (!r || utf8.empty()) return;
    GlyphFont& f = font(st, scale);
    const float spacing = st.letter_spacing * scale;
    const std::string plain = st.literal ? utf8 : strip_tags(utf8);
    const float w = word_width(f, plain, spacing);
    if (align == TextAlign::Center)
        x -= w * 0.5f;
    else if (align == TextAlign::Right)
        x -= w;
    x = std::floor(x + 0.5f);
    if (st.outline) {
        const float o = (std::max)(1.0f, st.outline_width * scale);
        const uint32_t oc = scale_alpha(st.outline, alpha);
        const float d[8][2] = {{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}};
        for (const auto& k : d) draw_run(*r, f, plain, st, oc, 0, x, baseline, spacing, k[0] * o, k[1] * o);
    }
    // Farbmarken: Wort für Wort, damit eine Marke das nächste Wort färbt.
    float pen = x;
    uint32_t pending = 0;
    std::string word;
    auto flush = [&]() {
        if (word.empty()) return;
        const uint32_t c = pending ? scale_alpha(pending, alpha) : scale_alpha(st.color, alpha);
        const uint32_t cb = pending ? 0 : (st.color_bottom ? scale_alpha(st.color_bottom, alpha) : 0);
        draw_run(*r, f, word, st, c, cb, pen, baseline, spacing, 0, 0);
        pen += word_width(f, word, spacing);
        word.clear();
        pending = 0;
    };
    for (size_t i = 0; i < utf8.size();) {
        if (utf8[i] == '<' && !st.literal) {
            flush();
            pending = parse_tag(utf8, i);
            continue;
        }
        if (utf8[i] == ' ') {
            flush();
            pen += float(f.space_width()) + spacing;
            ++i;
            continue;
        }
        word += utf8[i++];
    }
    flush();
}

Image TextPainter::mask(const std::string& utf8, const TextStyle& st, float scale, float x, float baseline,
                        TextAlign align, int* ox, int* oy) {
    GlyphFont& f = font(st, scale);
    const float spacing = st.letter_spacing * scale;
    const std::string plain = st.literal ? utf8 : strip_tags(utf8);
    const float w = word_width(f, plain, spacing);
    if (align == TextAlign::Center)
        x -= w * 0.5f;
    else if (align == TextAlign::Right)
        x -= w;
    x = std::floor(x + 0.5f);
    struct Placed {
        const Glyph* g;
        int x, y;
    };
    std::vector<Placed> placed;
    float pen = x;
    for (size_t i = 0; i < plain.size();) {
        const uint32_t cp = next_codepoint(plain, i);
        if (cp == ' ') {
            pen += float(f.space_width()) + spacing;
            continue;
        }
        const Glyph& g = f.glyph(cp);
        if (g.page >= 0)  // wie draw_run: auf ganze Pixel gesetzt
            placed.push_back(
                {&g, int(std::floor(pen + float(g.off_x) + 0.5f)), int(std::floor(baseline + float(g.off_y) + 0.5f))});
        pen += float(g.advance) + spacing;
    }
    if (placed.empty()) return Image();
    int x0 = placed[0].x, y0 = placed[0].y, x1 = x0, y1 = y0;
    for (const Placed& p : placed) {
        x0 = (std::min)(x0, p.x);
        y0 = (std::min)(y0, p.y);
        x1 = (std::max)(x1, p.x + p.g->src.w);
        y1 = (std::max)(y1, p.y + p.g->src.h);
    }
    Image out(x1 - x0, y1 - y0, 0x00ffffffu);
    for (const Placed& p : placed) {
        const Image& page = f.page(size_t(p.g->page));
        for (int yy = 0; yy < p.g->src.h; ++yy)
            for (int xx = 0; xx < p.g->src.w; ++xx) {
                const uint32_t a = page.at(p.g->src.x + xx, p.g->src.y + yy) >> 24;
                uint32_t& d = out.at(p.x - x0 + xx, p.y - y0 + yy);
                if (a > (d >> 24)) d = (a << 24) | 0x00ffffffu;
            }
    }
    *ox = x0;
    *oy = y0;
    return out;
}

std::vector<TextLine> TextPainter::wrap(const std::string& utf8, const TextStyle& st, float scale, float max_width) {
    GlyphFont& f = font(st, scale);
    const float spacing = st.letter_spacing * scale;
    const float space = float(f.space_width()) + spacing;
    std::vector<TextLine> lines;
    TextLine cur;
    uint32_t pending = 0;
    std::string word;
    auto end_line = [&](bool justify) {
        cur.justify = justify;
        lines.push_back(cur);
        cur = TextLine();
    };
    auto add_word = [&]() {
        if (word.empty()) return;
        TextWord w;
        w.text = word;
        w.color = pending;
        w.width = word_width(f, word, spacing);
        word.clear();
        pending = 0;
        const float with = cur.words.empty() ? w.width : cur.width + space + w.width;
        if (!cur.words.empty() && with >= max_width) {
            end_line(true);
            cur.words.push_back(w);
            cur.width = w.width;
        } else {
            cur.words.push_back(w);
            cur.width = with;
        }
    };
    for (size_t i = 0; i < utf8.size();) {
        const char c = utf8[i];
        if (c == '<' && !st.literal) {
            add_word();
            pending = parse_tag(utf8, i);
            continue;
        }
        if (c == ' ' || c == '\r' || c == '\t') {
            add_word();
            ++i;
            continue;
        }
        if (c == '\n') {
            add_word();
            end_line(false);
            ++i;
            continue;
        }
        word += c;
        ++i;
    }
    add_word();
    if (!cur.words.empty()) end_line(false);
    return lines;
}

void TextPainter::draw_lines(Renderer* r, const std::vector<TextLine>& lines, const TextStyle& st, float scale, float x,
                             float first_baseline, float line_step, float max_width, bool justify, float alpha) {
    if (!r) return;
    GlyphFont& f = font(st, scale);
    const float spacing = st.letter_spacing * scale;
    const float space = float(f.space_width()) + spacing;
    float y = first_baseline;
    for (const TextLine& line : lines) {
        float gap = space;
        if (justify && line.justify && line.words.size() > 1) {
            float words = 0;
            for (const TextWord& w : line.words) words += w.width;
            gap = (max_width - words) / float(line.words.size() - 1);
        }
        float pen = x;
        for (const TextWord& w : line.words) {
            const uint32_t c = scale_alpha(w.color ? w.color : st.color, alpha);
            const uint32_t cb = (!w.color && st.color_bottom) ? scale_alpha(st.color_bottom, alpha) : 0;
            draw_run(*r, f, w.text, st, c, cb, std::floor(pen + 0.5f), y, spacing, 0, 0);
            pen += w.width + gap;
        }
        y += line_step;
    }
}

}  // namespace sacred
