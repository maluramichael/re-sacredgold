#pragma once
// Gemeinsame Typen des Renderers (engine/gfx): Rechtecke, Ecken, Mischmodi, Ausgabeeinstellungen.
// Ohne Windows-Header, damit Spiel- und Oberflächencode sie ohne Fenster benutzen kann.
#include <cstdint>

namespace sacred {

// Ganzzahliges Rechteck in Pixeln (Texel bei Texturen), x/y oben links.
struct RectI {
    int x = 0, y = 0, w = 0, h = 0;
    bool empty() const { return w <= 0 || h <= 0; }
};

// Rechteck in Bildschirmpixeln mit Bruchteilen (skalierte Oberfläche, Sprites zwischen Pixeln).
struct RectF {
    float x = 0, y = 0, w = 0, h = 0;
};

inline RectI intersect(const RectI& a, const RectI& b) {
    const int x0 = a.x > b.x ? a.x : b.x, y0 = a.y > b.y ? a.y : b.y;
    const int x1 = (a.x + a.w) < (b.x + b.w) ? (a.x + a.w) : (b.x + b.w);
    const int y1 = (a.y + a.h) < (b.y + b.h) ? (a.y + a.h) : (b.y + b.h);
    RectI r;
    r.x = x0;
    r.y = y0;
    r.w = x1 > x0 ? x1 - x0 : 0;
    r.h = y1 > y0 ? y1 - y0 : 0;
    return r;
}

// Ecke eines Dreiecks im Bildschirmraum: x/y in Pixeln (Pixelmitte bei +0,5 wie im Software-Pfad, der
// D3D9-Pfad rechnet den halben Pixel selbst um), z von 0 (nah) bis 1 (fern), u/v auf die Textur
// normiert (0..1 über das ganze Bild, unabhängig von einer Auffüllung auf Zweierpotenzen), Farbe
// 0xAARRGGBB, wird mit dem Texel multipliziert. Kein 1/w: Sacred zeigt die Welt in fester
// Schrägansicht ohne Perspektive, affine Interpolation ist dafür genau.
struct Vertex {
    float x = 0, y = 0, z = 0;
    float u = 0, v = 0;
    uint32_t color = 0xffffffffu;
};

// Ecke mit zweitem Texturkoordinatenpaar für Renderer::draw_triangles_masked: (u, v) in der Farbtextur,
// (u2, v2) in der Maske, deren Alpha das Alpha der Ecke ersetzt (Bodenauflagen der Welt: Farbe aus der
// Bildkachel, Deckung aus der Maskenkachel, docs/module-world.md). Sonst wie Vertex.
struct Vertex2 {
    float x = 0, y = 0, z = 0;
    float u = 0, v = 0;
    float u2 = 0, v2 = 0;
    uint32_t color = 0xffffffffu;
};

// Mischung mit dem Ziel. Opaque: Quelle ersetzt. Alpha: q * a + z * (1 - a). Additive: z + q * a. Multiply: z * q (ohne
// Alpha, für die Weltfarbe von Tag und Nacht).
enum class BlendMode : uint8_t { Opaque, Alpha, Additive, Multiply };

// Z-Puffer: aus, prüfen (kleiner-gleich) und schreiben, nur prüfen (für durchsichtige Flächen), echt kleiner
// prüfen und schreiben (Once: bei gleichem z trifft jedes Pixel nur einmal, wie die Schablone der Schatten).
enum class DepthMode : uint8_t { Off, TestWrite, Test, Once };

enum class TextureFilter : uint8_t { Point, Linear };

// Speicherformat einer Textur. Argb4444 halbiert den Speicher (D3DFMT_A4R4G4B4, wie die meisten TEX in
// texture.pak gespeichert sind), Argb8888 ist verlustfrei.
enum class TexelFormat : uint8_t { Argb8888, Argb4444 };

// Kennung einer Textur des Renderers, 0 = keine (Rechteck einfarbig).
using TextureId = uint32_t;

// Fenstermodus. Borderless: randloses Fenster über den ganzen Monitor (Vorgabe für Vollbild, schnelles
// Umschalten, kein Moduswechsel des Monitors). Exclusive: echter Vollbildmodus mit Moduswechsel.
enum class WindowMode : uint8_t { Windowed, Borderless, Exclusive };

struct DisplaySettings {
    WindowMode mode = WindowMode::Windowed;
    // Windowed: Größe der Zeichenfläche des Fensters. Exclusive: Bildschirmmodus (der nächste vorhandene).
    // Borderless: unbenutzt, die Größe ist die des Monitors.
    int width = 1280;
    int height = 720;
    bool vsync = true;
};

const char* window_mode_name(WindowMode m);

}  // namespace sacred
