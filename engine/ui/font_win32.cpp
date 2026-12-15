// Schriften der Oberfläche über GDI (Windows): Anmelden der TTF-Dateien, Schrift anlegen und Glyphen rastern wie
// cFontTTF der Exe. Gegenstück für macOS: font_posix.cpp (stb_truetype). Seiten, Cache und Kodierung liegen in
// font.cpp.
#include <windows.h>

#include <algorithm>
#include <cstring>
#include <stdexcept>

#include "ui/font.h"

namespace sacred {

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
    HFONT font =
        CreateFontA(-em_, 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                    ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, font_face_name(face));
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
    g->off_x = 0;         // Quad beginnt am Stift
    g->off_y = -ascent_;  // Oberkante der Zelle = Oberkante der Zeile
}

}  // namespace sacred
