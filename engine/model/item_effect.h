#pragma once
// Zusatzschichten der Teile mit Item-Flag 0x100000: der Glanz, der durch die Löcher im Alpha der Teiltextur
// scheint (Seraphim: Flügelklingen, Gürtelstein, Armschienen). Gemeinsam für Heldenwahl und Welt.
//
// Herkunft (an der GOG-Exe 2.28 mit capstone gelesen, docs/module-model.md "Zusatzschichten"): 0x406510 zeichnet
// jeden Zustand des Modells dreimal: die Effekttextur des Typs (Items.pak +0x66) verschoben und ohne Licht, bei
// Art 1 darüber additiv FX_MULTITEXGLOW01 (0x401239), dann das Teil selbst beleuchtet, gemischt nach seinem Alpha
// und ohne Alphatest. Die Art steht in +0x6E (0x426520), die Zeit sind Millisekunden mod 65.536 (0x406592).
//
// Eigene Umsetzung: beide unteren Schichten werden in ein Bild zusammengerechnet (compose_effect_layer) und als
// eine Unterlage mit den Texturkoordinaten des Teils gezeichnet. Das gleicht dem Original, solange sich keine
// Vorderseiten desselben Zustands überdecken (dort addiert es den Glanz je Fläche).
//
// Nicht nachgebaut: die Arten 5 (Pulsieren der großen Dämonen), 8 (Hologramm der Seraphim) und 9 (Flügel 3111,
// laufende Bänder).
#include <cstdint>

#include "core/image.h"

namespace sacred {

class TextureLookup;

struct ItemEffect {
    int kind = 0;          // 0 keine, sonst 1 bis 4
    uint32_t texture = 0;  // Items.pak +0x66
};

// Arten, die hier gezeichnet werden.
constexpr bool item_effect_drawn(int kind) {
    return kind >= 1 && kind <= 4;
}

// Verschiebung der Texturkoordinaten: Effektschicht (u, v) und Glanzschicht (nur Art 1).
struct EffectShift {
    float u = 0, v = 0;
    float glow_u = 0, glow_v = 0;
    bool glow = false;
};

// Uhr der Schichten aus der Bildzeit in Sekunden.
uint16_t effect_clock(double seconds);
EffectShift effect_shift(int kind, uint16_t ms);

// Unterlage in der Größe der Effekttextur: je Texel die verschobene Effekttextur, bei s.glow plus die Glanztextur
// (gesättigt); Alpha der Effekttextur. glow darf nullptr sein.
void compose_effect_layer(const Image& effect, const Image* glow, const EffectShift& s, Image& out);
// Wie oben mit den Texturen aus texture.pak. false ohne Effekt oder ohne seine Textur.
bool effect_layer(TextureLookup& textures, const ItemEffect& e, uint16_t ms, Image& out);

// Draw mode 0xC (0x40C320), the worn pieces of the Vampiress's night form: texture times GRN_SHADETEXTURE04 (0x401330)
// times 2 times a pulsing gray, without light, added to what is there (ONE, ONE).
uint32_t shimmer_color(double seconds);
void compose_shimmer(const Image& piece, const Image& shade, Image& out);

}  // namespace sacred
