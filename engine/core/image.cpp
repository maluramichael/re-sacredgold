#include "core/image.h"

#include <cstring>

#include "core/file.h"

namespace sacred {
namespace {

uint32_t mix(uint32_t d, uint32_t s) {
    const uint32_t a = s >> 24;
    if (a == 255) return s;
    if (a == 0) return d;
    const uint32_t ia = 255 - a;
    const uint32_t r = (((s >> 16) & 255) * a + ((d >> 16) & 255) * ia) / 255;
    const uint32_t g = (((s >> 8) & 255) * a + ((d >> 8) & 255) * ia) / 255;
    const uint32_t b = ((s & 255) * a + (d & 255) * ia) / 255;
    const uint32_t da = d >> 24;
    const uint32_t oa = a + da * ia / 255;
    return (oa << 24) | (r << 16) | (g << 8) | b;
}

void put_u16(std::vector<uint8_t>& v, uint16_t x) {
    v.push_back(uint8_t(x));
    v.push_back(uint8_t(x >> 8));
}
void put_u32(std::vector<uint8_t>& v, uint32_t x) {
    for (int i = 0; i < 4; ++i) v.push_back(uint8_t(x >> (8 * i)));
}

}  // namespace

void blit_alpha(Image& dst, const Image& src, int x, int y) {
    for (int sy = 0; sy < src.height; ++sy) {
        const int dy = y + sy;
        if (dy < 0 || dy >= dst.height) continue;
        for (int sx = 0; sx < src.width; ++sx) {
            const int dx = x + sx;
            if (dx < 0 || dx >= dst.width) continue;
            dst.at(dx, dy) = mix(dst.at(dx, dy), src.at(sx, sy));
        }
    }
}

void blit_scaled_alpha(Image& dst, const Image& src, int x, int y, int w, int h) {
    if (src.empty() || w <= 0 || h <= 0) return;
    for (int ty = 0; ty < h; ++ty) {
        const int dy = y + ty;
        if (dy < 0 || dy >= dst.height) continue;
        const int sy = int(int64_t(ty) * src.height / h);
        for (int tx = 0; tx < w; ++tx) {
            const int dx = x + tx;
            if (dx < 0 || dx >= dst.width) continue;
            const int sx = int(int64_t(tx) * src.width / w);
            dst.at(dx, dy) = mix(dst.at(dx, dy), src.at(sx, sy));
        }
    }
}

void save_bmp(const std::string& path, const Image& img) {
    std::vector<uint8_t> out;
    const uint32_t data_size = uint32_t(img.width) * uint32_t(img.height) * 4;
    out.reserve(54 + data_size);
    out.push_back('B');
    out.push_back('M');
    put_u32(out, 54 + data_size);
    put_u32(out, 0);
    put_u32(out, 54);
    put_u32(out, 40);
    put_u32(out, uint32_t(img.width));
    put_u32(out, uint32_t(-img.height));  // negative Höhe: Zeilen von oben nach unten
    put_u16(out, 1);
    put_u16(out, 32);
    put_u32(out, 0);  // BI_RGB
    put_u32(out, data_size);
    put_u32(out, 2835);
    put_u32(out, 2835);
    put_u32(out, 0);
    put_u32(out, 0);
    const size_t at = out.size();
    out.resize(at + data_size);
    if (data_size) std::memcpy(out.data() + at, img.pixels.data(), data_size);
    write_file(path, out);
}

}  // namespace sacred
