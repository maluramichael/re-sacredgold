#include "ui/loading_bar.h"

#include <windows.h>

#include <cstring>

namespace sacred {

int loading_bar_fill(float percent) {
    // 0x6468B9: Wert <= 0,0001 wird 0, >= 100,0001 wird 100; dann ftol (abschneiden) von Prozent * -7.67f.
    double p = percent;
    if (!(p > 0.0001))
        p = 0;
    else if (!(p < 100.0001))
        p = 100;
    const double scaled = p * double(-7.67f);
    return 23 - int(scaled);  // int() schneidet zur Null hin ab wie ftol mit Rundungsart "abschneiden"
}

Image compose_loading_bar(const Image& full, const Image& empty, float percent, const std::string& step) {
    const int w = kLoadingBarW, h = kLoadingBarH;
    const int fill = loading_bar_fill(percent);
    Image out(w, h, 0xff000000u);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const Image& src = x < fill ? full : empty;
            if (x < src.width && y < src.height) out.at(x, y) = src.at(x, y) | 0xff000000u;
        }
    if (step.empty()) return out;

    // Text mit denselben GDI-Aufrufen wie das Original in eine DIB-Section, deren Pixel das Bild sind.
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;  // von oben
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bmp = dc ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    if (!bmp || !bits) {
        if (dc) DeleteDC(dc);
        return out;
    }
    std::memcpy(bits, out.pixels.data(), out.pixels.size() * 4);
    HGDIOBJ old_bmp = SelectObject(dc, bmp);
    LOGFONTA lf = {};
    lf.lfHeight = 20;
    lf.lfWeight = 400;
    std::strcpy(lf.lfFaceName, "Times New Roman");
    HFONT font = CreateFontIndirectA(&lf);
    HGDIOBJ old_font = font ? SelectObject(dc, font) : nullptr;
    SetBkMode(dc, TRANSPARENT);
    // Rechteck des Originals (105, 700, 919, 735) relativ zum Balken.
    RECT r = {0, 0, 919 - kLoadingBarX, 735 - kLoadingBarY};
    SetTextColor(dc, RGB(0, 0, 0));
    OffsetRect(&r, 2, 2);
    DrawTextA(dc, step.c_str(), int(step.size()), &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SetTextColor(dc, 0x00A5E8F8);
    OffsetRect(&r, -2, -2);
    DrawTextA(dc, step.c_str(), int(step.size()), &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    GdiFlush();
    std::memcpy(out.pixels.data(), bits, out.pixels.size() * 4);
    for (uint32_t& p : out.pixels) p |= 0xff000000u;  // GDI lässt das Alpha-Byte der Textpixel auf 0
    if (old_font) SelectObject(dc, old_font);
    if (font) DeleteObject(font);
    SelectObject(dc, old_bmp);
    DeleteObject(bmp);
    DeleteDC(dc);
    return out;
}

}  // namespace sacred
