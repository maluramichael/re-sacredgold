#include "ui/bmp.h"

#include <cstdint>
#include <stdexcept>
#include <vector>

#include "core/file.h"

namespace sacred {

Image decode_bmp(ByteView d) {
    if (d.size < 54 || d[0] != 'B' || d[1] != 'M') throw std::runtime_error("BMP: Kopf fehlt");
    const uint32_t pixel_offset = d.read<uint32_t>(10);
    const uint32_t info_size = d.read<uint32_t>(14);
    if (info_size < 40) throw std::runtime_error("BMP: BITMAPINFOHEADER zu kurz");
    const int32_t w = d.read<int32_t>(18);
    const int32_t h_raw = d.read<int32_t>(22);
    const uint16_t bits = d.read<uint16_t>(28);
    const uint32_t compression = d.read<uint32_t>(30);
    if (compression != 0) throw std::runtime_error("BMP: nur unkomprimiert (BI_RGB)");
    if (bits != 16 && bits != 24 && bits != 32) throw std::runtime_error("BMP: nur 16, 24 oder 32 Bit");
    if (h_raw < -16384) throw std::runtime_error("BMP: ungültige Größe");
    const bool top_down = h_raw < 0;
    const int32_t h = top_down ? -h_raw : h_raw;
    if (w <= 0 || h <= 0 || w > 16384 || h > 16384) throw std::runtime_error("BMP: ungültige Größe");
    const size_t stride = (size_t(w) * bits / 8 + 3) & ~size_t(3);
    if (pixel_offset > d.size || stride * size_t(h) > d.size - pixel_offset)
        throw std::runtime_error("BMP: Pixel reichen über das Dateiende");
    Image img(w, h);
    for (int32_t row = 0; row < h; ++row) {
        const uint8_t* src = d.data + pixel_offset + stride * size_t(row);
        const int32_t y = top_down ? row : h - 1 - row;
        uint32_t* dst = &img.pixels[size_t(y) * size_t(w)];
        for (int32_t x = 0; x < w; ++x) {
            uint32_t r, g, b;
            if (bits == 16) {
                // 5-5-5, oberstes Bit unbenutzt; jede Komponente auf 8 Bit durch Wiederholen der oberen Bits.
                const uint32_t p = uint32_t(src[2 * x]) | uint32_t(src[2 * x + 1]) << 8;
                r = (p >> 10) & 31;
                g = (p >> 5) & 31;
                b = p & 31;
                r = r << 3 | r >> 2;
                g = g << 3 | g >> 2;
                b = b << 3 | b >> 2;
            } else {
                const uint8_t* p = src + size_t(x) * (bits / 8);
                b = p[0];
                g = p[1];
                r = p[2];
            }
            dst[x] = 0xff000000u | r << 16 | g << 8 | b;
        }
    }
    return img;
}

Image load_bmp(const std::string& path) {
    const std::vector<uint8_t> data = read_file(path);
    try {
        return decode_bmp(ByteView(data.data(), data.size()));
    } catch (const std::exception& e) {
        throw std::runtime_error(path + ": " + e.what());
    }
}

}  // namespace sacred
