#pragma once
// Kleiner Software-Rasterizer für die Schrägansicht: texturierte Dreiecke in Bildschirmkoordinaten mit
// affiner Interpolation, wie das Original seine vortransformierten Vierecke (XYZRHW, rhw = 1) zeichnet
// (OpenSacred docs/02 §5.3). Abtastung nach nächstem Texel (Punktfilter, wie das Original bei Zoom <= 1,2,
// OpenSacred docs/re/drawing.md "Blending"), Füllregel oben/links, damit Nachbarrauten weder Lücken noch
// Doppelpixel haben.
#include <cstdint>

#include "core/image.h"

namespace sacred {

struct RasterVertex {
    float x = 0, y = 0;    // Bildschirmpixel (Pixelmitte bei +0,5)
    float u = 0, v = 0;    // Texel der ersten Textur
    float u2 = 0, v2 = 0;  // Texel der Maske (nur RasterMode::MaskAlpha)
    float shade = 1;       // Helligkeit 0..1 (Ecklicht)
    float alpha = 1;       // Deckkraft 0..1 (Flüssigkeitsoberfläche)
};

enum class RasterMode {
    Opaque,        // Farbe der Textur mal shade, ohne Mischung (Boden)
    TexAlpha,      // nach Texturalpha mal Eckalpha gemischt (Schatten, Miniaturen, Flüssigkeiten)
    TexAlphaTest,  // wie TexAlpha, Texel mit Alpha <= 0x40 verworfen (Sprites, docs/re/drawing.md "Blending")
    MaskAlpha,     // Farbe der Textur, Alpha aus der Maske an (u2, v2) (Bodenauflagen mit Maskenkachel)
};

struct RasterState {
    const Image* texture = nullptr;
    const Image* mask = nullptr;
    RasterMode mode = RasterMode::Opaque;
    bool wrap = false;  // Texturkoordinaten wiederholen statt am Rand halten
};

void raster_triangle(Image& dst, const RasterVertex& a, const RasterVertex& b, const RasterVertex& c,
                     const RasterState& st);

// Viereck als Streifen (a, b, c), (b, c, d) wie D3DPT_TRIANGLESTRIP mit vier Ecken.
inline void raster_strip(Image& dst, const RasterVertex& a, const RasterVertex& b, const RasterVertex& c,
                         const RasterVertex& d, const RasterState& st) {
    raster_triangle(dst, a, b, c, st);
    raster_triangle(dst, b, c, d, st);
}

// Mischt s über d nach Alpha a (0..255), Ergebnis deckend.
uint32_t blend_pixel(uint32_t d, uint32_t s_rgb, uint32_t a);

}  // namespace sacred
