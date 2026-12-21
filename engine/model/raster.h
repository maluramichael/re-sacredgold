#pragma once
// Kleiner Software-Rasterizer für die Modellansicht: Dreiecke mit perspektivisch richtiger Textur,
// Z-Puffer (1/w, größer ist näher), Alphatest und Alphamischung, Licht je Ecke (RGB, Gouraud).
// Bewusst unabhängig von engine/gfx (eigenes Paket); zeichnet in ein core/Image.
#include <cstdint>
#include <vector>

#include "core/image.h"
#include "model/math3d.h"

namespace sacred {

class RenderTarget {
public:
    RenderTarget() = default;
    RenderTarget(int w, int h) { resize(w, h); }
    void resize(int w, int h);
    void clear(uint32_t color);
    // Nur die Zeilen y mit y % step == start (jeder Faden löscht seine, model/raster.h ModelRasterState::row_start).
    void clear_rows(uint32_t color, int start, int step);
    // Hintergrund mit senkrechtem Verlauf, Tiefe gelöscht.
    void clear_gradient(uint32_t top, uint32_t bottom);

    Image color;
    std::vector<float> depth;  // 1/w, 0 = leer
};

// Ecke im Kameraraum (rechtshändig, Kamera blickt entlang -Z, +Y oben) mit Attributen.
struct ModelVertex {
    Vec3 view;
    float u = 0, v = 0;
    Vec3 light{1, 1, 1};  // Licht je Kanal (RGB) 0..1
};

struct ModelRasterState {
    float focal_x = 1, focal_y = 1;  // Projektion: x_ndc = focal_x * x / -z
    float near_z = 1;                // Nahebene (positiv)
    const Image* texture = nullptr;  // nullptr: flat_color
    uint32_t flat_color = 0xffb0b0b0u;
    uint8_t alpha_ref = 0x40;  // Texel mit Alpha <= alpha_ref fallen weg
    bool bilinear = true;
    bool alpha_test = true;   // false: jeder Texel wird gemischt und schreibt die Tiefe, auch Alpha 0
    bool depth_write = true;  // false: nur Tiefentest (Unterlagen, model/item_effect.h)
    bool cull_back = false;   // Rückseiten weglassen (auf dem Schirm im Uhrzeigersinn)
    // Nur Zeilen y mit y % row_step == row_start (Aufteilung auf Fäden, jede Zeile sieht die Dreiecke in gleicher
    // Reihenfolge).
    int row_start = 0, row_step = 1;
};

// Kanalwert 0..255 auf ganze Zahl runden. Über int (float nach uint32_t ist auf x86 ein Aufruf), ohne lround (ebenso).
inline uint32_t round_u8(float v) {
    // NOLINTNEXTLINE(bugprone-incorrect-roundings): v in 0..255, lround wäre je Pixel ein Aufruf
    return uint32_t(int(v + 0.5f));
}

// Bilinear mit Wiederholung, u und v in Bildbreiten.
uint32_t sample_wrapped(const Image& img, float u, float v);

// Zeichnet ein Dreieck (beide Umlaufrichtungen), schneidet an der Nahebene. Gibt gezeichnete Pixel zurück.
uint32_t draw_triangle(RenderTarget& rt, const ModelRasterState& st, const ModelVertex& a, const ModelVertex& b,
                       const ModelVertex& c);

// Linie im Kameraraum (für Skelett und Boden), mit Tiefentest gegen den Z-Puffer, ohne ihn zu schreiben.
void draw_line(RenderTarget& rt, const ModelRasterState& st, Vec3 a, Vec3 b, uint32_t color);

}  // namespace sacred
