#include "model/item_effect.h"

#include <algorithm>
#include <cmath>

#include "model/raster.h"
#include "model/render.h"

namespace sacred {

uint16_t effect_clock(double seconds) {
    return uint16_t(uint64_t((std::max)(0.0, seconds) * 1000.0));
}

EffectShift effect_shift(int kind, uint16_t ms) {
    const float t = float(ms);
    EffectShift s;
    switch (kind) {
        case 1:  // 0x4065e3: 0x89071C = 1/16384, 0x890718 = 1/32767
            s.u = s.v = t / 16384.0f;
            s.glow_u = s.glow_v = t / 32767.0f;
            s.glow = true;
            break;
        case 2:
            s.v = t / 2048.0f;
            break;  // 0x406649
        case 3:
            s.u = t / 2048.0f;
            break;  // 0x40667e
        case 4:
            s.u = t / 1024.0f;
            break;  // 0x4066b3
        default:
            break;
    }
    return s;
}

void compose_effect_layer(const Image& effect, const Image* glow, const EffectShift& s, Image& out) {
    if (effect.empty()) {
        out = Image();
        return;
    }
    if (out.width != effect.width || out.height != effect.height) out = Image(effect.width, effect.height);
    const bool add = s.glow && glow && !glow->empty();
    for (int y = 0; y < out.height; ++y) {
        const float v = (float(y) + 0.5f) / float(out.height);
        for (int x = 0; x < out.width; ++x) {
            const float u = (float(x) + 0.5f) / float(out.width);
            uint32_t c = sample_wrapped(effect, u + s.u, v + s.v);
            if (add) {
                const uint32_t g = sample_wrapped(*glow, u + s.glow_u, v + s.glow_v);
                uint32_t sum = c & 0xff000000u;
                for (int sh = 0; sh < 24; sh += 8) sum |= (std::min)(255u, ((c >> sh) & 255) + ((g >> sh) & 255)) << sh;
                c = sum;
            }
            out.pixels[size_t(y) * size_t(out.width) + size_t(x)] = c;
        }
    }
}

// (1.75 - 0.25 sin(0.004 ms)) * 127.9 (0x40C4B9 to 0x40C4D7).
uint32_t shimmer_color(double seconds) {
    const uint32_t g = uint32_t((1.75 - 0.25 * std::sin(seconds * 4.0)) * 127.9);
    return 0xff000000u | g << 16 | g << 8 | g;
}

void compose_shimmer(const Image& piece, const Image& shade, Image& out) {
    out = Image(piece.width, piece.height);
    for (int y = 0; y < out.height; ++y) {
        const float v = (float(y) + 0.5f) / float(out.height);
        for (int x = 0; x < out.width; ++x) {
            const size_t at = size_t(y) * size_t(out.width) + size_t(x);
            const uint32_t a = piece.pixels[at], b = sample_wrapped(shade, (float(x) + 0.5f) / float(out.width), v);
            uint32_t c = 0xff000000u;
            for (int sh = 0; sh < 24; sh += 8)
                c |= (std::min)(255u, ((a >> sh) & 255) * ((b >> sh) & 255) * 2 / 255) << sh;
            out.pixels[at] = c;
        }
    }
}

bool effect_layer(TextureLookup& textures, const ItemEffect& e, uint16_t ms, Image& out) {
    if (!item_effect_drawn(e.kind) || !e.texture) return false;
    const Image* effect = textures.get_by_index(e.texture);
    if (!effect) return false;
    const EffectShift s = effect_shift(e.kind, ms);
    // 0x40123a lädt die Glanztextur beim Start des Modellzeichners (cGranny +0x98) nach diesem Namen.
    compose_effect_layer(*effect, s.glow ? textures.get("FX_MULTITEXGLOW01") : nullptr, s, out);
    return true;
}

}  // namespace sacred
