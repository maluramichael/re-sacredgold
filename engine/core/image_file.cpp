#include "core/image_file.h"

#include <cstring>
#include <stdexcept>

#include "core/file.h"
#include "re/inflate.h"

namespace sacred {
namespace {

[[noreturn]] void fail(const char* what, const std::string& detail = std::string()) {
    throw std::runtime_error(detail.empty() ? std::string(what) : std::string(what) + ": " + detail);
}

uint32_t argb(uint32_t a, uint32_t r, uint32_t g, uint32_t b) {
    return a << 24 | r << 16 | g << 8 | b;
}

// 5 Bit nach 8 Bit (Wert x 255 / 31, gerundet).
uint32_t five_to_eight(uint32_t v) {
    return (v * 255 + 15) / 31;
}

// --- TGA ---------------------------------------------------------------------------------------------

struct TgaHeader {
    uint8_t id_length = 0, cmap_type = 0, type = 0;
    uint16_t cmap_first = 0, cmap_length = 0;
    uint8_t cmap_bits = 0;
    uint16_t width = 0, height = 0;
    uint8_t bits = 0, descriptor = 0;
};

TgaHeader read_tga_header(ByteView f) {
    if (f.size < 18) fail("TGA", "kürzer als der Kopf");
    TgaHeader h;
    h.id_length = f[0];
    h.cmap_type = f[1];
    h.type = f[2];
    h.cmap_first = f.read<uint16_t>(3);
    h.cmap_length = f.read<uint16_t>(5);
    h.cmap_bits = f[7];
    h.width = f.read<uint16_t>(12);
    h.height = f.read<uint16_t>(14);
    h.bits = f[16];
    h.descriptor = f[17];
    return h;
}

// Ein Pixel aus bytes Bytes (little-endian) nach 0xAARRGGBB.
uint32_t tga_color(const uint8_t* p, int bits, int alpha_bits) {
    switch (bits) {
        case 32:
            return argb(p[3], p[2], p[1], p[0]);
        case 24:
            return argb(255, p[2], p[1], p[0]);
        case 15:
        case 16: {
            const uint32_t v = uint32_t(p[0]) | uint32_t(p[1]) << 8;
            const uint32_t a = (bits == 16 && alpha_bits == 1) ? ((v & 0x8000) ? 255u : 0u) : 255u;
            return argb(a, five_to_eight((v >> 10) & 31), five_to_eight((v >> 5) & 31), five_to_eight(v & 31));
        }
        default:
            return 0;
    }
}

void check_tga_header(const TgaHeader& h) {
    const int kind = h.type & 7;  // 1 Farbtabelle, 2 Echtfarbe, 3 Grau
    if (h.type != 1 && h.type != 2 && h.type != 3 && h.type != 9 && h.type != 10 && h.type != 11)
        fail("TGA", "Bildtyp " + std::to_string(h.type) + " nicht unterstützt");
    if (h.width == 0 || h.height == 0) fail("TGA", "Größe 0");
    if (kind == 2 && h.bits != 15 && h.bits != 16 && h.bits != 24 && h.bits != 32)
        fail("TGA", std::to_string(h.bits) + " Bit je Pixel nicht unterstützt");
    if (kind == 3 && h.bits != 8) fail("TGA", "Graustufen nur mit 8 Bit");
    if (kind == 1 && (h.bits != 8 || h.cmap_type != 1)) fail("TGA", "Farbtabelle nur mit 8-Bit-Index");
}

// The colour table at pos, if there is one; pos moves behind it.
std::vector<uint32_t> read_tga_palette(ByteView f, const TgaHeader& h, size_t& pos) {
    std::vector<uint32_t> palette;
    if (h.cmap_type != 1) return palette;
    const int entry_bytes = (h.cmap_bits + 7) / 8;
    if (h.cmap_bits != 15 && h.cmap_bits != 16 && h.cmap_bits != 24 && h.cmap_bits != 32)
        fail("TGA", "Farbtabelle mit " + std::to_string(h.cmap_bits) + " Bit");
    const size_t bytes = size_t(h.cmap_length) * size_t(entry_bytes);
    if (pos + bytes > f.size) fail("TGA", "Farbtabelle reicht über das Dateiende");
    palette.resize(h.cmap_length);
    for (size_t i = 0; i < palette.size(); ++i)
        palette[i] = tga_color(f.data + pos + i * size_t(entry_bytes), h.cmap_bits, h.cmap_bits == 16 ? 1 : 0);
    pos += bytes;
    return palette;
}

// One pixel of the file to 0xAARRGGBB, by the kind of the picture.
struct TgaPixels {
    const TgaHeader& h;
    const std::vector<uint32_t>& palette;
    int kind;
    int alpha_bits;

    uint32_t convert(const uint8_t* p) const {
        if (kind == 3) return argb(255, p[0], p[0], p[0]);
        if (kind == 1) {
            const int idx = int(p[0]) - int(h.cmap_first);
            if (idx < 0 || size_t(idx) >= palette.size()) return 0;
            return palette[size_t(idx)];
        }
        return tga_color(p, h.bits, alpha_bits);
    }
};

// Pixel in Dateireihenfolge, mit RLE.
void read_tga_runs(ByteView f, size_t pos, size_t count, int pixel_bytes, const TgaPixels& tp,
                   std::vector<uint32_t>& px) {
    while (px.size() < count) {
        if (pos >= f.size) fail("TGA", "RLE-Daten enden zu früh");
        const uint8_t packet = f.data[pos++];
        const size_t n = size_t(packet & 0x7F) + 1;
        if (packet & 0x80) {
            if (pos + size_t(pixel_bytes) > f.size) fail("TGA", "RLE-Daten enden zu früh");
            const uint32_t c = tp.convert(f.data + pos);
            pos += size_t(pixel_bytes);
            for (size_t k = 0; k < n && px.size() < count; ++k) px.push_back(c);
        } else {
            if (pos + n * size_t(pixel_bytes) > f.size) fail("TGA", "RLE-Daten enden zu früh");
            for (size_t k = 0; k < n && px.size() < count; ++k)
                px.push_back(tp.convert(f.data + pos + k * size_t(pixel_bytes)));
            pos += n * size_t(pixel_bytes);
        }
    }
}

// 32 Bit ohne Alpha-Angabe und überall Alpha 0: viele Programme schreiben so deckende Bilder.
void make_opaque_if_no_alpha(std::vector<uint32_t>& px) {
    for (uint32_t c : px)
        if (c >> 24) return;
    for (uint32_t& c : px) c |= 0xff000000u;
}

}  // namespace

Image decode_tga(ByteView f) {
    const TgaHeader h = read_tga_header(f);
    check_tga_header(h);
    const bool rle = (h.type & 8) != 0;
    const int alpha_bits = h.descriptor & 15;
    size_t pos = 18 + size_t(h.id_length);
    const std::vector<uint32_t> palette = read_tga_palette(f, h, pos);
    const TgaPixels tp{h, palette, h.type & 7, alpha_bits};

    const int pixel_bytes = (h.bits + 7) / 8;
    const size_t count = size_t(h.width) * size_t(h.height);
    // The least the pixels take in the file: a run packet gives at most 128. Checked before anything is allocated.
    const size_t left = pos < f.size ? f.size - pos : 0;
    const size_t least = rle ? (count - 1) / 128 + 1 : count;
    if (least > left / (size_t(pixel_bytes) + (rle ? 1 : 0))) fail("TGA", "Bilddaten reichen über das Dateiende");
    std::vector<uint32_t> px;
    px.reserve(count);
    if (!rle) {
        for (size_t i = 0; i < count; ++i) px.push_back(tp.convert(f.data + pos + i * size_t(pixel_bytes)));
    } else {
        read_tga_runs(f, pos, count, pixel_bytes, tp, px);
    }
    if (h.bits == 32 && alpha_bits == 0) make_opaque_if_no_alpha(px);

    const bool top_down = (h.descriptor & 0x20) != 0;
    const bool right_to_left = (h.descriptor & 0x10) != 0;
    Image img(h.width, h.height);
    for (int y = 0; y < img.height; ++y) {
        const int sy = top_down ? y : img.height - 1 - y;
        for (int x = 0; x < img.width; ++x) {
            const int sx = right_to_left ? img.width - 1 - x : x;
            img.at(x, y) = px[size_t(sy) * size_t(img.width) + size_t(sx)];
        }
    }
    return img;
}

// --- PNG ---------------------------------------------------------------------------------------------

namespace {

const uint8_t kPngSignature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};

uint32_t be32(const uint8_t* p) {
    return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}
uint16_t be16(const uint8_t* p) {
    return uint16_t(uint32_t(p[0]) << 8 | p[1]);
}

bool is_png(ByteView f) {
    return f.size >= 8 && std::memcmp(f.data, kPngSignature, 8) == 0;
}

int png_channels(int color_type) {
    switch (color_type) {
        case 0:
            return 1;
        case 2:
            return 3;
        case 3:
            return 1;
        case 4:
            return 2;
        case 6:
            return 4;
        default:
            return 0;
    }
}

uint8_t paeth(int a, int b, int c) {
    const int p = a + b - c;
    const int pa = p > a ? p - a : a - p;
    const int pb = p > b ? p - b : b - p;
    const int pc = p > c ? p - c : c - p;
    if (pa <= pb && pa <= pc) return uint8_t(a);
    if (pb <= pc) return uint8_t(b);
    return uint8_t(c);
}

// Hebt die Filter eines Teilbilds auf (in place). data zeigt auf das erste Filterbyte, rows Zeilen zu 1 + stride.
void unfilter(uint8_t* data, size_t rows, size_t stride, size_t bpp) {
    std::vector<uint8_t> zero(stride, 0);
    const uint8_t* prev = zero.data();
    for (size_t y = 0; y < rows; ++y) {
        uint8_t* row = data + y * (stride + 1);
        const uint8_t filter = row[0];
        uint8_t* cur = row + 1;
        switch (filter) {
            case 0:
                break;
            case 1:
                for (size_t i = bpp; i < stride; ++i) cur[i] = uint8_t(cur[i] + cur[i - bpp]);
                break;
            case 2:
                for (size_t i = 0; i < stride; ++i) cur[i] = uint8_t(cur[i] + prev[i]);
                break;
            case 3:
                for (size_t i = 0; i < stride; ++i) {
                    const int left = i >= bpp ? cur[i - bpp] : 0;
                    cur[i] = uint8_t(cur[i] + ((left + prev[i]) >> 1));
                }
                break;
            case 4:
                for (size_t i = 0; i < stride; ++i) {
                    const int left = i >= bpp ? cur[i - bpp] : 0;
                    const int up_left = i >= bpp ? prev[i - bpp] : 0;
                    cur[i] = uint8_t(cur[i] + paeth(left, prev[i], up_left));
                }
                break;
            default:
                fail("PNG", "unbekannter Zeilenfilter " + std::to_string(filter));
        }
        prev = cur;
    }
}

struct PngInfo {
    uint32_t width = 0, height = 0;
    int depth = 0, color_type = 0, interlace = 0, channels = 0;
    std::vector<uint32_t> palette;  // 0xAARRGGBB
    bool has_key = false;           // tRNS bei Farbtyp 0 oder 2
    uint32_t key[3] = {0, 0, 0};    // Grau bzw. R, G, B in voller Tiefe
};

// Rohwert einer Probe in voller Tiefe.
uint32_t sample(const uint8_t* row, uint32_t x, int c, const PngInfo& info) {
    const int d = info.depth;
    if (d == 8) return row[size_t(x) * size_t(info.channels) + size_t(c)];
    if (d == 16) return be16(row + (size_t(x) * size_t(info.channels) + size_t(c)) * 2);
    const size_t bit = size_t(x) * size_t(d);
    const int shift = 8 - d - int(bit % 8);
    return (row[bit / 8] >> shift) & ((1u << d) - 1);
}

uint32_t to8(uint32_t v, int depth) {
    if (depth == 8) return v;
    if (depth == 16) return v >> 8;
    return v * 255 / ((1u << depth) - 1);
}

uint32_t png_pixel(const uint8_t* row, uint32_t x, const PngInfo& info) {
    const int d = info.depth;
    switch (info.color_type) {
        case 0: {
            const uint32_t g = sample(row, x, 0, info);
            const uint32_t a = (info.has_key && g == info.key[0]) ? 0 : 255;
            const uint32_t v = to8(g, d);
            return argb(a, v, v, v);
        }
        case 2: {
            const uint32_t r = sample(row, x, 0, info), g = sample(row, x, 1, info), b = sample(row, x, 2, info);
            const uint32_t a = (info.has_key && r == info.key[0] && g == info.key[1] && b == info.key[2]) ? 0 : 255;
            return argb(a, to8(r, d), to8(g, d), to8(b, d));
        }
        case 3: {
            const uint32_t i = sample(row, x, 0, info);
            if (i >= info.palette.size()) fail("PNG", "Farbindex außerhalb der Farbtabelle");
            return info.palette[i];
        }
        case 4: {
            const uint32_t v = to8(sample(row, x, 0, info), d);
            return argb(to8(sample(row, x, 1, info), d), v, v, v);
        }
        default:
            return argb(to8(sample(row, x, 3, info), d), to8(sample(row, x, 0, info), d),
                        to8(sample(row, x, 1, info), d), to8(sample(row, x, 2, info), d));
    }
}

bool valid_depth(int color_type, int depth) {
    switch (color_type) {
        case 0:
            return depth == 1 || depth == 2 || depth == 4 || depth == 8 || depth == 16;
        case 3:
            return depth == 1 || depth == 2 || depth == 4 || depth == 8;
        case 2:
        case 4:
        case 6:
            return depth == 8 || depth == 16;
        default:
            return false;
    }
}

}  // namespace

Image decode_png(ByteView f) {
    if (!is_png(f)) fail("PNG", "Signatur fehlt");
    PngInfo info;
    std::vector<uint8_t> idat;
    std::vector<uint8_t> trns;
    bool have_header = false, have_end = false;
    size_t pos = 8;
    while (pos + 12 <= f.size && !have_end) {
        const uint32_t len = be32(f.data + pos);
        if (len > f.size - pos - 12) fail("PNG", "Block reicht über das Dateiende");
        const uint8_t* type = f.data + pos + 4;
        const uint8_t* data = type + 4;
        const uint32_t crc = be32(data + len);
        if (re::crc32(type, size_t(len) + 4) != crc)
            fail("PNG", "Prüfsumme des Blocks " + std::string(reinterpret_cast<const char*>(type), 4) + " falsch");
        if (std::memcmp(type, "IHDR", 4) == 0) {
            if (len < 13) fail("PNG", "IHDR zu kurz");
            info.width = be32(data);
            info.height = be32(data + 4);
            info.depth = data[8];
            info.color_type = data[9];
            info.interlace = data[12];
            if (data[10] != 0 || data[11] != 0) fail("PNG", "unbekannte Kompression oder Filtermethode");
            if (info.interlace > 1) fail("PNG", "unbekannter Zeilensprung");
            if (!valid_depth(info.color_type, info.depth))
                fail("PNG", "Farbtyp " + std::to_string(info.color_type) + " mit Tiefe " + std::to_string(info.depth));
            info.channels = png_channels(info.color_type);
            if (info.width == 0 || info.height == 0 || info.width > 16384 || info.height > 16384)
                fail("PNG", "Größe " + std::to_string(info.width) + "x" + std::to_string(info.height));
            have_header = true;
        } else if (std::memcmp(type, "PLTE", 4) == 0) {
            if (len % 3 != 0 || len > 768) fail("PNG", "PLTE kaputt");
            info.palette.resize(len / 3);
            for (size_t i = 0; i < info.palette.size(); ++i)
                info.palette[i] = argb(255, data[3 * i], data[3 * i + 1], data[3 * i + 2]);
        } else if (std::memcmp(type, "tRNS", 4) == 0) {
            trns.assign(data, data + len);
        } else if (std::memcmp(type, "IDAT", 4) == 0) {
            idat.insert(idat.end(), data, data + len);
        } else if (std::memcmp(type, "IEND", 4) == 0) {
            have_end = true;
        } else if ((type[0] & 0x20) == 0) {
            fail("PNG", "unbekannter kritischer Block " + std::string(reinterpret_cast<const char*>(type), 4));
        }
        pos += 12 + size_t(len);
    }
    if (!have_header) fail("PNG", "IHDR fehlt");
    if (idat.empty()) fail("PNG", "IDAT fehlt");
    if (info.color_type == 3) {
        if (info.palette.empty()) fail("PNG", "Farbtabelle fehlt");
        for (size_t i = 0; i < trns.size() && i < info.palette.size(); ++i)
            info.palette[i] = (info.palette[i] & 0x00ffffffu) | uint32_t(trns[i]) << 24;
    } else if (info.color_type == 0 && trns.size() >= 2) {
        info.has_key = true;
        info.key[0] = be16(trns.data());
    } else if (info.color_type == 2 && trns.size() >= 6) {
        info.has_key = true;
        for (int c = 0; c < 3; ++c) info.key[c] = be16(trns.data() + 2 * c);
    }

    const size_t bits_per_pixel = size_t(info.channels) * size_t(info.depth);
    const size_t bpp = bits_per_pixel >= 8 ? bits_per_pixel / 8 : 1;
    // Teilbilder: ohne Zeilensprung eins, mit Adam7 sieben (Start x, Start y, Schritt x, Schritt y).
    struct Pass {
        uint32_t x0, y0, dx, dy;
    };
    static const Pass kNone[1] = {{0, 0, 1, 1}};
    static const Pass kAdam7[7] = {{0, 0, 8, 8}, {4, 0, 8, 8}, {0, 4, 4, 8}, {2, 0, 4, 4},
                                   {0, 2, 2, 4}, {1, 0, 2, 2}, {0, 1, 1, 2}};
    const Pass* passes = info.interlace ? kAdam7 : kNone;
    const int pass_count = info.interlace ? 7 : 1;
    size_t expected = 0;
    for (int p = 0; p < pass_count; ++p) {
        const Pass& ps = passes[p];
        if (ps.x0 >= info.width || ps.y0 >= info.height) continue;
        const size_t w = (info.width - ps.x0 + ps.dx - 1) / ps.dx, h = (info.height - ps.y0 + ps.dy - 1) / ps.dy;
        expected += h * (1 + (w * bits_per_pixel + 7) / 8);
    }
    std::vector<uint8_t> raw = re::zlib_decompress(ByteView(idat.data(), idat.size()), expected);
    if (raw.size() < expected)
        fail("PNG",
             "Bilddaten zu kurz (" + std::to_string(raw.size()) + " statt " + std::to_string(expected) + " Byte)");

    Image img(int(info.width), int(info.height));
    size_t offset = 0;
    for (int p = 0; p < pass_count; ++p) {
        const Pass& ps = passes[p];
        if (ps.x0 >= info.width || ps.y0 >= info.height) continue;
        const uint32_t w = (info.width - ps.x0 + ps.dx - 1) / ps.dx, h = (info.height - ps.y0 + ps.dy - 1) / ps.dy;
        const size_t stride = (size_t(w) * bits_per_pixel + 7) / 8;
        uint8_t* base = raw.data() + offset;
        unfilter(base, h, stride, bpp);
        for (uint32_t y = 0; y < h; ++y) {
            const uint8_t* row = base + size_t(y) * (stride + 1) + 1;
            for (uint32_t x = 0; x < w; ++x)
                img.at(int(ps.x0 + x * ps.dx), int(ps.y0 + y * ps.dy)) = png_pixel(row, x, info);
        }
        offset += size_t(h) * (stride + 1);
    }
    return img;
}

Image decode_image_file(ByteView f) {
    return is_png(f) ? decode_png(f) : decode_tga(f);
}

Image load_image_file(const std::string& path) {
    const std::vector<uint8_t> data = read_file(path);
    try {
        return decode_image_file(ByteView(data.data(), data.size()));
    } catch (const std::exception& e) {
        throw std::runtime_error(path + ": " + e.what());
    }
}

bool image_file_size(const std::string& path, int* width, int* height) {
    try {
        RandomAccessFile file(path);
        const std::vector<uint8_t> head = file.read_up_to(0, 32);
        const ByteView v(head.data(), head.size());
        int w = 0, h = 0;
        if (is_png(v)) {
            if (head.size() < 24 || std::memcmp(head.data() + 12, "IHDR", 4) != 0) return false;
            w = int(be32(head.data() + 16));
            h = int(be32(head.data() + 20));
        } else {
            if (head.size() < 18) return false;
            const TgaHeader th = read_tga_header(v);
            const int t = th.type;
            if (t != 1 && t != 2 && t != 3 && t != 9 && t != 10 && t != 11) return false;
            w = th.width;
            h = th.height;
        }
        if (w <= 0 || h <= 0) return false;
        if (width) *width = w;
        if (height) *height = h;
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

// --- Schreiben ---------------------------------------------------------------------------------------

namespace {

void put16(std::vector<uint8_t>& v, uint16_t x) {
    v.push_back(uint8_t(x));
    v.push_back(uint8_t(x >> 8));
}
void put_be32(std::vector<uint8_t>& v, uint32_t x) {
    for (int i = 3; i >= 0; --i) v.push_back(uint8_t(x >> (8 * i)));
}
void put_bgra(std::vector<uint8_t>& v, uint32_t c) {
    v.push_back(uint8_t(c));
    v.push_back(uint8_t(c >> 8));
    v.push_back(uint8_t(c >> 16));
    v.push_back(uint8_t(c >> 24));
}

void png_chunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
    put_be32(out, uint32_t(data.size()));
    const size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    put_be32(out, re::crc32(out.data() + start, out.size() - start));
}

}  // namespace

std::vector<uint8_t> encode_tga(const Image& img, bool rle) {
    std::vector<uint8_t> out(18, 0);
    out[2] = rle ? 10 : 2;
    out[12] = uint8_t(img.width);
    out[13] = uint8_t(img.width >> 8);
    out[14] = uint8_t(img.height);
    out[15] = uint8_t(img.height >> 8);
    out[16] = 32;
    out[17] = 0x28;  // erste Zeile oben, 8 Alpha-Bits
    const std::vector<uint32_t>& px = img.pixels;
    if (!rle) {
        for (uint32_t c : px) put_bgra(out, c);
        return out;
    }
    size_t i = 0;
    while (i < px.size()) {
        size_t run = 1;
        while (i + run < px.size() && run < 128 && px[i + run] == px[i]) ++run;
        if (run >= 2) {
            out.push_back(uint8_t(0x80 | (run - 1)));
            put_bgra(out, px[i]);
            i += run;
            continue;
        }
        size_t n = 1;
        while (i + n < px.size() && n < 128 && !(i + n + 1 < px.size() && px[i + n] == px[i + n + 1])) ++n;
        out.push_back(uint8_t(n - 1));
        for (size_t k = 0; k < n; ++k) put_bgra(out, px[i + k]);
        i += n;
    }
    return out;
}

std::vector<uint8_t> encode_png(const Image& img) {
    const size_t stride = size_t(img.width) * 4;
    std::vector<uint8_t> raw;
    raw.reserve(size_t(img.height) * (stride + 1));
    std::vector<uint8_t> prev(stride, 0), cur(stride);
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            const uint32_t c = img.at(x, y);
            cur[size_t(x) * 4 + 0] = uint8_t(c >> 16);
            cur[size_t(x) * 4 + 1] = uint8_t(c >> 8);
            cur[size_t(x) * 4 + 2] = uint8_t(c);
            cur[size_t(x) * 4 + 3] = uint8_t(c >> 24);
        }
        const uint8_t filter = uint8_t(y % 5);
        raw.push_back(filter);
        for (size_t i = 0; i < stride; ++i) {
            const int a = i >= 4 ? cur[i - 4] : 0, b = prev[i], c = i >= 4 ? prev[i - 4] : 0;
            int pred = 0;
            switch (filter) {
                case 1:
                    pred = a;
                    break;
                case 2:
                    pred = b;
                    break;
                case 3:
                    pred = (a + b) >> 1;
                    break;
                case 4:
                    pred = paeth(a, b, c);
                    break;
                default:
                    break;
            }
            raw.push_back(uint8_t(cur[i] - pred));
        }
        prev = cur;
    }
    // zlib: Kopf 78 01, ungepackte Blöcke zu höchstens 65.535 Byte, Adler-32.
    std::vector<uint8_t> z = {0x78, 0x01};
    size_t pos = 0;
    do {
        const size_t n = raw.size() - pos < 65535 ? raw.size() - pos : 65535;
        const bool last = pos + n == raw.size();
        z.push_back(last ? 1 : 0);
        put16(z, uint16_t(n));
        put16(z, uint16_t(~n));
        z.insert(z.end(), raw.begin() + std::ptrdiff_t(pos), raw.begin() + std::ptrdiff_t(pos + n));
        pos += n;
    } while (pos < raw.size());
    uint32_t s1 = 1, s2 = 0;
    for (uint8_t b : raw) {
        s1 = (s1 + b) % 65521;
        s2 = (s2 + s1) % 65521;
    }
    put_be32(z, s2 << 16 | s1);

    std::vector<uint8_t> out(kPngSignature, kPngSignature + 8);
    std::vector<uint8_t> ihdr;
    put_be32(ihdr, uint32_t(img.width));
    put_be32(ihdr, uint32_t(img.height));
    ihdr.push_back(8);  // Tiefe
    ihdr.push_back(6);  // RGBA
    ihdr.push_back(0);
    ihdr.push_back(0);
    ihdr.push_back(0);
    png_chunk(out, "IHDR", ihdr);
    png_chunk(out, "IDAT", z);
    png_chunk(out, "IEND", {});
    return out;
}

}  // namespace sacred
