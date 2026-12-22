// Step name of the loading bar on macOS, the counterpart of loading_bar_win32.cpp: Times New Roman of the system, drawn
// by stb_truetype (its implementation is in font_posix.cpp). Sizes as in GDI: lfHeight 20 is the height of the cell,
// ascent plus descent of the OS/2 table. Without hinting the strokes differ from GDI by fractions of a pixel.
#include <algorithm>
#include <cmath>
#include <vector>

#include "core/file.h"
#include "core/log.h"
#include "gfx/types.h"
#include "ui/loading_bar.h"

#include "../../third_party/stb/stb_truetype.h"

namespace sacred {
namespace {

constexpr int kCellHeight = 20;

struct SystemFont {
    std::vector<uint8_t> bytes;
    stbtt_fontinfo info = {};
    float scale = 0;
    int ascent = 0;
    bool valid = false;
};

SystemFont open_font() {
    SystemFont f;
    for (const char* path : {"/System/Library/Fonts/Supplemental/Times New Roman.ttf",
                             "/usr/share/fonts/truetype/liberation/LiberationSerif-Regular.ttf"}) {
        if (!file_exists(path)) continue;
        f.bytes = read_file(path);
        f.valid = stbtt_InitFont(&f.info, f.bytes.data(), stbtt_GetFontOffsetForIndex(f.bytes.data(), 0)) != 0;
        int asc = 0, desc = 0, gap = 0;
        // winAscent and winDescent; in Times New Roman they equal the values of hhea.
        if (f.valid) stbtt_GetFontVMetrics(&f.info, &asc, &desc, &gap);
        f.valid = f.valid && asc > desc;
        if (!f.valid) continue;
        f.scale = float(kCellHeight) / float(asc - desc);
        f.ascent = int(std::lround(double(asc) * double(f.scale)));
        return f;
    }
    log_line("Loading bar: no Times New Roman on this system, no step names");
    return f;
}

int advance(const SystemFont& f, unsigned char c) {
    int adv = 0, lsb = 0;
    stbtt_GetCodepointHMetrics(&f.info, c, &adv, &lsb);
    return int(std::lround(double(adv) * double(f.scale)));
}

void blend(uint32_t& pixel, uint32_t color, uint32_t cover) {
    uint32_t out = 0xff000000u;
    for (int s = 0; s < 24; s += 8)
        out |= ((((color >> s) & 255u) * cover + ((pixel >> s) & 255u) * (255u - cover) + 127u) / 255u) << s;
    pixel = out;
}

// Where the next character goes: left and upper edge of its cell.
struct Pen {
    int x, y;
    uint32_t color;
};

void draw_character(Image& out, const SystemFont& f, unsigned char c, const Pen& pen) {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    stbtt_GetCodepointBitmapBox(&f.info, c, f.scale, f.scale, &x0, &y0, &x1, &y1);
    const RectI box{pen.x + x0, pen.y + f.ascent + y0, x1 - x0, y1 - y0};
    if (box.empty()) return;
    std::vector<uint8_t> cover(size_t(box.w) * size_t(box.h));
    stbtt_MakeCodepointBitmap(&f.info, cover.data(), box.w, box.h, box.w, f.scale, f.scale, c);
    const RectI seen = intersect(box, RectI{0, 0, out.width, out.height});
    for (int y = seen.y; y < seen.y + seen.h; ++y)
        for (int x = seen.x; x < seen.x + seen.w; ++x)
            blend(out.at(x, y), pen.color, cover[size_t(y - box.y) * size_t(box.w) + size_t(x - box.x)]);
}

void draw_text(Image& out, const SystemFont& f, const std::string& text, Pen pen) {
    for (const char ch : text) {
        const auto c = static_cast<unsigned char>(ch);
        draw_character(out, f, c, pen);
        pen.x += advance(f, c);
    }
}

}  // namespace

void draw_loading_text(Image& bar, const std::string& step) {
    static const SystemFont font = open_font();
    if (!font.valid) return;
    int width = 0;
    for (const char c : step) width += advance(font, static_cast<unsigned char>(c));
    // DT_CENTER and DT_VCENTER in the rectangle of the original, (105, 700, 919, 735).
    const int x = (919 - kLoadingBarX - width) / 2, y = (735 - kLoadingBarY - kCellHeight) / 2;
    draw_text(bar, font, step, Pen{x + 2, y + 2, 0xff000000u});
    draw_text(bar, font, step, Pen{x, y, 0xfff8e8a5u});
}

}  // namespace sacred
