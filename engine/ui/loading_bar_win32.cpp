// Schrittname des Ladebalkens mit GDI (Windows), wie das Original ihn zeichnet. Gegenstück für macOS:
// loading_bar_posix.cpp.
#include <windows.h>

#include <cstring>

#include "ui/loading_bar.h"

namespace sacred {

void draw_loading_text(Image& bar, const std::string& step) {
    const int w = bar.width, h = bar.height;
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
        return;
    }
    std::memcpy(bits, bar.pixels.data(), bar.pixels.size() * 4);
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
    std::memcpy(bar.pixels.data(), bits, bar.pixels.size() * 4);
    for (uint32_t& p : bar.pixels) p |= 0xff000000u;  // GDI lässt das Alpha-Byte der Textpixel auf 0
    if (old_font) SelectObject(dc, old_font);
    if (font) DeleteObject(font);
    SelectObject(dc, old_bmp);
    DeleteObject(bmp);
    DeleteDC(dc);
}

}  // namespace sacred
