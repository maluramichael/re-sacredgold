#include "ui/font.h"

#include <windows.h>

#include <algorithm>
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
    HFONT font = CreateFontA(-em_, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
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
    cap_height_ = -glyph('H').off_y;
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

void GlyphFont::rasterize(uint32_t cp, Glyph* g) {
    HDC dc = static_cast<HDC>(dc_);
    wchar_t ch = cp <= 0xFFFF ? wchar_t(cp) : wchar_t(0xFFFD);
    SIZE ext = {};
    GetTextExtentPoint32W(dc, &ch, 1, &ext);
    g->advance = int(ext.cx);
    if (cp == ' ' || cp == 0xA0 || cp < 32) return;
    // Geglättete Glyphe über GetGlyphOutlineW mit GGO_GRAY4_BITMAP: gehintet, Deckung in 17 Stufen (0..16),
    // unabhängig von der Kantenglättung des Systems und der gasp-Tabelle der Schrift (TextOut mit
    // ANTIALIASED_QUALITY glättet AntiquaSSK bei 17 Pixeln nicht, belegt in tests/test_ui.cpp). Das Original
    // schneidet die Deckung ebenfalls auf 16 Stufen (OpenSacred menus.md "The choice of the hero").
    GLYPHMETRICS gm = {};
    MAT2 m = {};
    m.eM11.value = 1;
    m.eM22.value = 1;
    const DWORD size = GetGlyphOutlineW(dc, UINT(ch), GGO_GRAY4_BITMAP, &gm, 0, nullptr, &m);
    if (size == GDI_ERROR || size == 0 || gm.gmBlackBoxX == 0 || gm.gmBlackBoxY == 0) return;
    std::vector<uint8_t> buf(size);
    if (GetGlyphOutlineW(dc, UINT(ch), GGO_GRAY4_BITMAP, &gm, size, buf.data(), &m) == GDI_ERROR) return;
    const int w = int(gm.gmBlackBoxX), h = int(gm.gmBlackBoxY);
    const size_t pitch = (size_t(w) + 3) & ~size_t(3);  // Zeilen auf DWORD ausgerichtet
    if (pitch * size_t(h) > buf.size()) return;
    int page = 0, px = 0, py = 0;
    if (!place(w, h, &page, &px, &py)) return;
    Image& img = pages_[size_t(page)].img;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const uint32_t v = (std::min)(16u, uint32_t(buf[size_t(y) * pitch + size_t(x)]));
            img.at(px + x, py + y) = (v * 255 / 16) << 24 | 0x00ffffffu;
        }
    pages_[size_t(page)].dirty = true;
    g->page = page;
    g->src = RectI{px, py, w, h};
    g->off_x = gm.gmptGlyphOrigin.x;
    g->off_y = -gm.gmptGlyphOrigin.y;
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
