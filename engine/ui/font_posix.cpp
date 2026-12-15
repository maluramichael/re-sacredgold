// Schriften der Oberfläche auf macOS (Gegenstück zu font_win32.cpp, GDI): die TTF-Dateien des Spiels rastert
// stb_truetype (third_party/stb, gemeinfrei oder MIT). Die Maße folgen GDI: Geviert = Pixelgröße, Aufstieg und Abstieg
// aus winAscent und winDescent der OS/2-Tabelle, Vorschub und Zelle = abgerundeter Vorschub der Glyphe, die Zelle liegt
// mit 1 Pixel Rand wie bei cFontTTF; die Deckung wird auf 4 Bit gebracht (glyph_alpha4) wie im Original. Das Hinting
// von GDI fehlt, Striche können deshalb um Bruchteile eines Pixels abweichen. Seiten, Cache und Kodierung liegen in
// font.cpp.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <stdexcept>
#include <vector>

#include "core/file.h"
#include "core/log.h"
#include "ui/font.h"

#define STB_TRUETYPE_IMPLEMENTATION
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#endif
#include "../../third_party/stb/stb_truetype.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

namespace sacred {
namespace {

// Angemeldete Schriften: TTF-Bytes je Schnitt (Gegenstück zu AddFontResourceEx unter Windows). Die Bytes bleiben
// stehen, solange eine Schrift sie benutzt: stb_truetype hält Zeiger darauf.
std::map<int, std::shared_ptr<std::vector<uint8_t>>>& registry() {
    static std::map<int, std::shared_ptr<std::vector<uint8_t>>> r;
    return r;
}

bool ends_with_no_case(const std::string& s, const std::string& tail) {
    if (s.size() < tail.size()) return false;
    for (size_t i = 0; i < tail.size(); ++i) {
        char a = s[s.size() - tail.size() + i], b = tail[i];
        if (a >= 'A' && a <= 'Z') a = char(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = char(b - 'A' + 'a');
        if (a != b) return false;
    }
    return true;
}

uint16_t be16(const uint8_t* p) {
    return uint16_t(p[0] << 8 | p[1]);
}

struct FontImpl {
    std::shared_ptr<std::vector<uint8_t>> bytes;  // hält die Daten am Leben
    stbtt_fontinfo info = {};
    float scale = 0;
    bool valid = false;
};

FontImpl* impl(void* p) {
    return static_cast<FontImpl*>(p);
}

}  // namespace

FontLibrary::~FontLibrary() {
    for (const std::string& f : files_)
        for (int face = 0; face < 2; ++face)
            if (ends_with_no_case(f, font_face_file(FontFace(face)) + 5)) registry().erase(face);  // ohne "font/"
}

bool FontLibrary::add(const std::string& path) {
    try {
        for (int face = 0; face < 2; ++face) {
            if (!ends_with_no_case(path, font_face_file(FontFace(face)) + 5)) continue;  // ohne "font/"
            auto bytes = std::make_shared<std::vector<uint8_t>>(read_file(path));
            stbtt_fontinfo probe;
            if (!stbtt_InitFont(&probe, bytes->data(), stbtt_GetFontOffsetForIndex(bytes->data(), 0))) return false;
            registry()[face] = std::move(bytes);
            files_.push_back(path);
            return true;
        }
    } catch (const std::exception&) {
    }
    return false;
}

GlyphFont::GlyphFont(FontFace face, int pixel_em) : face_(face), em_(pixel_em < 4 ? 4 : pixel_em) {
    auto* f = new FontImpl;
    font_ = f;
    auto it = registry().find(int(face));
    face_found_ = it != registry().end();
    if (!face_found_ && !registry().empty()) it = registry().begin();  // die andere Schrift statt keiner
    if (it != registry().end()) {
        f->bytes = it->second;
        f->valid = stbtt_InitFont(&f->info, f->bytes->data(), stbtt_GetFontOffsetForIndex(f->bytes->data(), 0)) != 0;
    }
    if (f->valid) {
        f->scale = stbtt_ScaleForMappingEmToPixels(&f->info, float(em_));
        // GDI: tmAscent/tmDescent aus winAscent und winDescent (OS/2), sonst aus hhea.
        int asc = 0, desc = 0, gap = 0;
        const uint32_t os2 = stbtt__find_table(f->info.data, uint32_t(f->info.fontstart), "OS/2");
        if (os2) {
            asc = be16(f->info.data + os2 + 74);
            desc = be16(f->info.data + os2 + 76);
        } else {
            stbtt_GetFontVMetrics(&f->info, &asc, &desc, &gap);
            desc = -desc;
        }
        ascent_ = int(std::lround(double(asc) * double(f->scale)));
        descent_ = int(std::lround(double(desc) * double(f->scale)));
    } else {
        // Ohne Schriftdatei (ein Test ohne Spieldaten): leere Glyphen mit plausiblen Maßen.
        ascent_ = (em_ * 4 + 2) / 5;
        descent_ = em_ - ascent_;
    }
    height_ = ascent_ + descent_;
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
    delete impl(font_);
}

void GlyphFont::rasterize(uint32_t cp, Glyph* g) {
    FontImpl* f = impl(font_);
    const int codepoint = cp <= 0xFFFF ? int(cp) : 0xFFFD;
    if (!f->valid) {
        g->advance = std::max(2, em_ / 2);
        return;
    }
    int adv = 0, lsb = 0;
    stbtt_GetCodepointHMetrics(&f->info, codepoint, &adv, &lsb);
    // Zelle wie DrawText mit DT_CALCRECT: Breite des Vorschubs, Höhe der Zeile, mindestens 2 x 2.
    const int gw = std::max(2, int(std::lround(double(adv) * double(f->scale))));
    const int gh = std::max(2, height_);
    g->advance = gw;  // Vorschub gw + 1: das + 1 kommt aus TextStyle::letter_spacing
    if (cp == ' ' || cp == 0xA0 || cp < 32) return;
    const int cw = gw + 2, chh = gh + 2;
    std::vector<uint8_t> cover(size_t(cw) * size_t(chh), 0);
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    stbtt_GetCodepointBitmapBox(&f->info, codepoint, f->scale, f->scale, &x0, &y0, &x1, &y1);
    const int bw = x1 - x0, bh = y1 - y0;
    if (bw > 0 && bh > 0) {
        std::vector<uint8_t> bmp(size_t(bw) * size_t(bh), 0);
        stbtt_MakeCodepointBitmap(&f->info, bmp.data(), bw, bh, bw, f->scale, f->scale, codepoint);
        // Stift bei (1, 1 + Aufstieg) in der Zelle; DrawText schneidet am Rechteck (1, 1, 1 + gw, 1 + gh) ab.
        for (int y = 0; y < bh; ++y)
            for (int x = 0; x < bw; ++x) {
                const int cx = 1 + x0 + x, cy = 1 + ascent_ + y0 + y;
                if (cx < 1 || cx >= 1 + gw || cy < 1 || cy >= 1 + gh) continue;
                cover[size_t(cy) * size_t(cw) + size_t(cx)] = bmp[size_t(y) * size_t(bw) + size_t(x)];
            }
    }
    std::vector<uint8_t> cell4(cover.size());
    bool any = false;
    for (size_t i = 0; i < cover.size(); ++i) {
        const uint32_t v = cover[i];
        cell4[i] = uint8_t(glyph_alpha4(v << 16 | v << 8 | v));
        any = any || cell4[i];
    }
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
