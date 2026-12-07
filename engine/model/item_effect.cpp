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
