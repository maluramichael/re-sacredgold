#include "ui/font.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "gfx/renderer.h"

namespace sacred {
namespace {

constexpr int kPageSize = 1024;

}  // namespace

const char* font_face_name(FontFace f) { return f == FontFace::Carolingia ? "Carolingia" : "AntiquaSSK"; }
const char* font_face_file(FontFace f) {
    return f == FontFace::Carolingia ? "font/CAROLING.TTF" : "font/ANTQS__.TTF";
}

// Schrifttabelle der GOG-Exe bei VA 0xA1CDB4 (font.h): Punktgrößen 13, 12, 16, 20, 16, 18, 8.
int original_font_pixels(int entry) {
    static const int points[8] = {0, 13, 12, 16, 20, 16, 18, 8};
    const int p = (entry >= 1 && entry <= 7) ? points[entry] : 13;
    return MulDiv(p, 96, 72);
}

FontFace original_font_face(int entry) {
    return (entry == 2 || entry == 4 || entry == 5 || entry == 6) ? FontFace::Carolingia : FontFace::Antiqua;
}

FontLibrary::~FontLibrary() {
    for (const std::string& f : files_) RemoveFontResourceExA(f.c_str(), FR_PRIVATE, nullptr);
}

bool FontLibrary::add(const std::string& path) {
    if (AddFontResourceExA(path.c_str(), FR_PRIVATE, nullptr) <= 0) return false;
    files_.push_back(path);
    return true;
}

GlyphFont::GlyphFont(FontFace face, int pixel_em) : face_(face), em_(pixel_em < 4 ? 4 : pixel_em) {
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    ReleaseDC(nullptr, screen);
    if (!dc) throw std::runtime_error("Schrift: CreateCompatibleDC fehlgeschlagen");
    dc_ = dc;
    // Wie cFontTTF (0x64B506): Höhe -MulDiv(Punkt, 96, 72), Gewicht 500, ANTIALIASED_QUALITY (Schalter AA).
    HFONT font = CreateFontA(-em_, 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
                             CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                             font_face_name(face));
    if (!font) throw std::runtime_error(std::string("Schrift: CreateFont fehlgeschlagen: ") + font_face_name(face));
    font_ = font;
    old_font_ = SelectObject(dc, font);
    char name[LF_FACESIZE] = {};
    GetTextFaceA(dc, LF_FACESIZE, name);
    face_found_ = _stricmp(name, font_face_name(face)) == 0;
    TEXTMETRICA tm = {};
    GetTextMetricsA(dc, &tm);
    ascent_ = tm.tmAscent;
    descent_ = tm.tmDescent;
    height_ = tm.tmHeight;
    // Versalhöhe: oberste gedeckte Zeile des "H" unter der Zeilenoberkante (die Glyphe beginnt dort).
    const Glyph& h = glyph('H');
    int first = 0;
    if (h.page >= 0) {
        const Image& img = pages_[size_t(h.page)].img;
        for (first = 0; first < h.src.h; ++first) {
            bool any = false;
            for (int x = 0; x < h.src.w && !any; ++x) any = (img.at(h.src.x + x, h.src.y + first) >> 24) > 0x40;
            if (any) break;
        }
    }
    cap_height_ = ascent_ - first;
}

GlyphFont::~GlyphFont() {
    HDC dc = static_cast<HDC>(dc_);
    if (dc) {
        if (old_font_) SelectObject(dc, static_cast<HGDIOBJ>(old_font_));
        DeleteDC(dc);
    }
    if (font_) DeleteObject(static_cast<HGDIOBJ>(font_));
}

const Glyph& GlyphFont::glyph(uint32_t cp) {
    auto it = glyphs_.find(cp);
    if (it != glyphs_.end()) return it->second;
    Glyph g;
    g.codepoint = cp;
    rasterize(cp, &g);
    return glyphs_.emplace(cp, g).first->second;
}

bool GlyphFont::place(int w, int h, int* page, int* x, int* y) {
    if (w + 2 > kPageSize || h + 2 > kPageSize) return false;
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (pages_.empty() || attempt == 1) {
            Page p;
            p.img = Image(kPageSize, kPageSize, 0x00ffffffu);
            pages_.push_back(std::move(p));
        }
        Page& p = pages_.back();
        if (p.shelf_x + w + 2 > kPageSize) {  // neue Zeile
            p.shelf_y += p.shelf_h;
            p.shelf_x = 0;
            p.shelf_h = 0;
        }
        if (p.shelf_y + h + 2 <= kPageSize) {
            *page = int(pages_.size()) - 1;
            *x = p.shelf_x + 1;
            *y = p.shelf_y + 1;
            p.shelf_x += w + 2;
            p.shelf_h = (std::max)(p.shelf_h, h + 2);
            return true;
        }
    }
    return false;
}

// 4-Bit-Deckung eines GDI-Pixels wie cFontTTF beim Kopieren in die Glyphenseite (Sacred.exe 0x64BAE0): Weiß gibt 15,
// Schwarz 0, sonst der abgeschnittene Mittelwert der drei 4-Bit-Kanäle, mindestens 1, wenn ihre Summe über 1 liegt.
int glyph_alpha4(uint32_t rgb) {
    const int r4 = int((rgb >> 20) & 0xf), g4 = int((rgb >> 12) & 0xf), b4 = int((rgb >> 4) & 0xf);
    const int v = (r4 << 8) | (g4 << 4) | b4;
    if (v == 0xfff) return 15;
    if (v == 0) return 0;
    const int sum = r4 + g4 + b4;
    int a = sum / 3;
    if (a == 0 && sum > 1) a = 1;
    return a;
}

// Glyphenbild wie das Original es auf dem Schirm zeigt (Sacred.exe 0x64C4EF): die Zelle (gw+2) x (gh+2) mit 1 Pixel
// Rand liegt als ARGB4444 in der Seite; das Quad ist (gw+1) x (gh+1) Pixel groß, seine UV laufen von Zelle 1,0
// bis gw+1,5 (bzw. gh+1,5), gefiltert linear (Schalter FF, 0x643605), und D3D tastet Pixel px an ihrer Ecke ab.
// Pixel px liest die Zelle also bei 1 + px * (gw + 0,5) / (gw + 1), bilinear mit Texelmitten bei i + 0,5. Daher
// sind die Striche des Originals um etwa einen Pixel breiter und an den Kanten halb gedeckt.
Image original_glyph(const std::vector<uint8_t>& cell4, int gw, int gh) {
    const int cw = gw + 2, ch = gh + 2;
    auto at = [&](int x, int y) -> float {
        x = x < 0 ? 0 : (x >= cw ? cw - 1 : x);
        y = y < 0 ? 0 : (y >= ch ? ch - 1 : y);
        return float(cell4[size_t(y) * size_t(cw) + size_t(x)]) / 15.0f;
    };
    Image out(gw + 1, gh + 1, 0x00ffffffu);
    for (int py = 0; py <= gh; ++py)
        for (int px = 0; px <= gw; ++px) {
            const float cx = 1.0f + float(px) * (float(gw) + 0.5f) / float(gw + 1) - 0.5f;
            const float cy = 1.0f + float(py) * (float(gh) + 0.5f) / float(gh + 1) - 0.5f;
            const int x0 = int(std::floor(cx)), y0 = int(std::floor(cy));
            const float fx = cx - float(x0), fy = cy - float(y0);
            const float v = (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy) +
                            (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy;
            const uint32_t a8 = uint32_t(v * 255.0f + 0.5f);
            out.at(px, py) = (a8 > 255 ? 255u : a8) << 24 | 0x00ffffffu;
        }
    return out;
}

void GlyphFont::rasterize(uint32_t cp, Glyph* g) {
    HDC dc = static_cast<HDC>(dc_);
    wchar_t ch = cp <= 0xFFFF ? wchar_t(cp) : wchar_t(0xFFFD);
    // Wie cFontTTF (0x64B6E1): DrawText mit DT_CALCRECT ab (1, 1) misst die Zelle, gw x gh, mindestens 2 x 2
    // (0x64B746; das Original begrenzt auf 64, die Engine rastert in Zielgröße und lässt größere zu).
    RECT rc = {1, 1, 1 + 8 * em_, 1 + 8 * em_};
    DrawTextW(dc, &ch, 1, &rc, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
    const int gw = (std::max)(2, int(rc.right - rc.left)), gh = (std::max)(2, int(rc.bottom - rc.top));
    g->advance = gw;  // Vorschub gw + 1: das + 1 kommt aus TextStyle::letter_spacing
    if (cp == ' ' || cp == 0xA0 || cp < 32) return;
    // Weiß auf Schwarz, OPAQUE, in eine 32-Bit-DIB (Original: 32-bpp-Fläche 256 x 256, Text ab (1, 1)).
    const int cw = gw + 2, chh = gh + 2;
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = cw;
    bi.bmiHeader.biHeight = -chh;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp || !bits) {
        if (bmp) DeleteObject(bmp);
        return;
    }
    std::memset(bits, 0, size_t(cw) * size_t(chh) * 4);
    HGDIOBJ old = SelectObject(dc, bmp);
    SetTextColor(dc, RGB(255, 255, 255));
    SetBkColor(dc, RGB(0, 0, 0));
    SetBkMode(dc, OPAQUE);
    RECT draw = {1, 1, 1 + gw, 1 + gh};
    DrawTextW(dc, &ch, 1, &draw, DT_SINGLELINE | DT_NOPREFIX);
    GdiFlush();
    std::vector<uint8_t> cell4(size_t(cw) * size_t(chh));
    const uint32_t* px32 = static_cast<const uint32_t*>(bits);
    bool any = false;
    for (size_t i = 0; i < cell4.size(); ++i) {
        cell4[i] = uint8_t(glyph_alpha4(px32[i]));
        any = any || cell4[i];
    }
    SelectObject(dc, old);
    DeleteObject(bmp);
    if (!any) return;
    const Image glyph_img = original_glyph(cell4, gw, gh);
    int page = 0, ppx = 0, ppy = 0;
    if (!place(glyph_img.width, glyph_img.height, &page, &ppx, &ppy)) return;
    Image& img = pages_[size_t(page)].img;
    for (int y = 0; y < glyph_img.height; ++y)
        for (int x = 0; x < glyph_img.width; ++x) img.at(ppx + x, ppy + y) = glyph_img.at(x, y);
    pages_[size_t(page)].dirty = true;
    g->page = page;
    g->src = RectI{ppx, ppy, glyph_img.width, glyph_img.height};
    g->off_x = 0;            // Quad beginnt am Stift
    g->off_y = -ascent_;     // Oberkante der Zelle = Oberkante der Zeile
}

TextureId GlyphFont::texture(Renderer& r, int page) {
    if (page < 0 || size_t(page) >= pages_.size()) return 0;
    Page& p = pages_[size_t(page)];
    if (!p.tex) {
        p.tex = r.create_texture(p.img);
        p.dirty = false;
    } else if (p.dirty) {
        r.update_texture(p.tex, p.img);
        p.dirty = false;
    }
    return p.tex;
}

void GlyphFont::drop_textures(Renderer& r) {
    for (Page& p : pages_) {
        if (p.tex) r.destroy_texture(p.tex);
        p.tex = 0;
        p.dirty = true;
    }
}

GlyphFont& FontCache::get(FontFace face, int pixel_em) {
    const std::pair<int, int> key(int(face), pixel_em);
    auto it = fonts_.find(key);
    if (it != fonts_.end()) return *it->second;
    auto f = std::make_unique<GlyphFont>(face, pixel_em);
    GlyphFont& ref = *f;
    fonts_.emplace(key, std::move(f));
    return ref;
}

void FontCache::clear(Renderer* r) {
    if (r)
        for (auto& kv : fonts_) kv.second->drop_textures(*r);
    fonts_.clear();
}

uint32_t next_codepoint(const std::string& s, size_t& i) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    auto cont = [&](size_t k) -> int {
        if (i + k >= s.size()) return -1;
        const unsigned char d = static_cast<unsigned char>(s[i + k]);
        return (d & 0xC0) == 0x80 ? int(d & 0x3F) : -1;
    };
    if (c < 0x80) {
        ++i;
        return c;
    }
    if ((c & 0xE0) == 0xC0) {
        const int a = cont(1);
        if (a >= 0) {
            i += 2;
            return uint32_t(c & 0x1F) << 6 | uint32_t(a);
        }
    } else if ((c & 0xF0) == 0xE0) {
        const int a = cont(1), b = cont(2);
        if (a >= 0 && b >= 0) {
            i += 3;
            return uint32_t(c & 0x0F) << 12 | uint32_t(a) << 6 | uint32_t(b);
        }
    } else if ((c & 0xF8) == 0xF0) {
        const int a = cont(1), b = cont(2), d = cont(3);
        if (a >= 0 && b >= 0 && d >= 0) {
            i += 4;
            return uint32_t(c & 0x07) << 18 | uint32_t(a) << 12 | uint32_t(b) << 6 | uint32_t(d);
        }
    }
    ++i;
    return 0xFFFD;
}

}  // namespace sacred
