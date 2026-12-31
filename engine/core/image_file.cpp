#include "core/image_file.h"

#include <cstring>
#include <stdexcept>
#include <utility>

#include "core/file.h"
#include "re/png.h"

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

}  // namespace

Image decode_tga(ByteView f) {
    const TgaHeader h = read_tga_header(f);
    const int kind = h.type & 7;  // 1 Farbtabelle, 2 Echtfarbe, 3 Grau
    const bool rle = (h.type & 8) != 0;
    if (h.type != 1 && h.type != 2 && h.type != 3 && h.type != 9 && h.type != 10 && h.type != 11)
        fail("TGA", "Bildtyp " + std::to_string(h.type) + " nicht unterstützt");
    if (h.width == 0 || h.height == 0) fail("TGA", "Größe 0");
    if (kind == 2 && h.bits != 15 && h.bits != 16 && h.bits != 24 && h.bits != 32)
        fail("TGA", std::to_string(h.bits) + " Bit je Pixel nicht unterstützt");
    if (kind == 3 && h.bits != 8) fail("TGA", "Graustufen nur mit 8 Bit");
    if (kind == 1 && (h.bits != 8 || h.cmap_type != 1)) fail("TGA", "Farbtabelle nur mit 8-Bit-Index");
    const int alpha_bits = h.descriptor & 15;

    size_t pos = 18 + size_t(h.id_length);
    std::vector<uint32_t> palette;
    if (h.cmap_type == 1) {
        const int entry_bytes = (h.cmap_bits + 7) / 8;
        if (h.cmap_bits != 15 && h.cmap_bits != 16 && h.cmap_bits != 24 && h.cmap_bits != 32)
            fail("TGA", "Farbtabelle mit " + std::to_string(h.cmap_bits) + " Bit");
        const size_t bytes = size_t(h.cmap_length) * size_t(entry_bytes);
        if (pos + bytes > f.size) fail("TGA", "Farbtabelle reicht über das Dateiende");
        palette.resize(h.cmap_length);
        for (size_t i = 0; i < palette.size(); ++i)
            palette[i] = tga_color(f.data + pos + i * size_t(entry_bytes), h.cmap_bits, h.cmap_bits == 16 ? 1 : 0);
        pos += bytes;
    }

    const int pixel_bytes = (h.bits + 7) / 8;
    const size_t count = size_t(h.width) * size_t(h.height);
    auto convert = [&](const uint8_t* p) -> uint32_t {
        if (kind == 3) return argb(255, p[0], p[0], p[0]);
        if (kind == 1) {
            const int idx = int(p[0]) - int(h.cmap_first);
            if (idx < 0 || size_t(idx) >= palette.size()) return 0;
            return palette[size_t(idx)];
        }
        return tga_color(p, h.bits, alpha_bits);
    };

    // The least the pixels take in the file: a run packet gives at most 128. Checked before anything is allocated.
    const size_t left = pos < f.size ? f.size - pos : 0;
    const size_t least = rle ? (count - 1) / 128 + 1 : count;
    if (least > left / (size_t(pixel_bytes) + (rle ? 1 : 0))) fail("TGA", "Bilddaten reichen über das Dateiende");
    // Pixel in Dateireihenfolge.
    std::vector<uint32_t> px;
    px.reserve(count);
    if (!rle) {
        for (size_t i = 0; i < count; ++i) px.push_back(convert(f.data + pos + i * size_t(pixel_bytes)));
    } else {
        while (px.size() < count) {
            if (pos >= f.size) fail("TGA", "RLE-Daten enden zu früh");
            const uint8_t packet = f.data[pos++];
            const size_t n = size_t(packet & 0x7F) + 1;
            if (packet & 0x80) {
                if (pos + size_t(pixel_bytes) > f.size) fail("TGA", "RLE-Daten enden zu früh");
                const uint32_t c = convert(f.data + pos);
                pos += size_t(pixel_bytes);
                for (size_t k = 0; k < n && px.size() < count; ++k) px.push_back(c);
            } else {
                if (pos + n * size_t(pixel_bytes) > f.size) fail("TGA", "RLE-Daten enden zu früh");
                for (size_t k = 0; k < n && px.size() < count; ++k)
                    px.push_back(convert(f.data + pos + k * size_t(pixel_bytes)));
                pos += n * size_t(pixel_bytes);
            }
        }
    }

    // 32 Bit ohne Alpha-Angabe und überall Alpha 0: viele Programme schreiben so deckende Bilder.
    if (h.bits == 32 && alpha_bits == 0) {
        bool all_zero = true;
        for (uint32_t c : px)
            if (c >> 24) {
                all_zero = false;
                break;
            }
        if (all_zero)
            for (uint32_t& c : px) c |= 0xff000000u;
    }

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

bool is_png(ByteView f) {
    return f.size >= 8 && std::memcmp(f.data, kPngSignature, 8) == 0;
}

}  // namespace

Image decode_png(ByteView f) {
    re::Pixels decoded;
    std::string error;
    if (!re::decode_png(f, &decoded, &error)) throw std::runtime_error(error);

    Image img;
    img.width = decoded.width;
    img.height = decoded.height;
    img.pixels = std::move(decoded.argb);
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
            if (!re::png_size(v, &w, &h)) return false;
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

void put_bgra(std::vector<uint8_t>& v, uint32_t c) {
    v.push_back(uint8_t(c));
    v.push_back(uint8_t(c >> 8));
    v.push_back(uint8_t(c >> 16));
    v.push_back(uint8_t(c >> 24));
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
    if (img.width <= 0 || img.height <= 0 || uint64_t(img.width) * uint64_t(img.height) != img.pixels.size()) return {};
    std::vector<uint8_t> rgba;
    rgba.reserve(img.pixels.size() * 4);
    for (uint32_t pixel : img.pixels) {
        rgba.push_back(uint8_t(pixel >> 16));
        rgba.push_back(uint8_t(pixel >> 8));
        rgba.push_back(uint8_t(pixel));
        rgba.push_back(uint8_t(pixel >> 24));
    }
    return re::encode_png_rgba(rgba.data(), img.width, img.height);
}

}  // namespace sacred
