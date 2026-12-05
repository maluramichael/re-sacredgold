#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace sacred {

// Bild mit 32 Bit je Pixel als 0xAARRGGBB (im Speicher B, G, R, A wie D3DFMT_A8R8G8B8 und 32-Bit-BMP),
// Zeilen von oben nach unten.
struct Image {
    int width = 0;
    int height = 0;
    std::vector<uint32_t> pixels;

    Image() = default;
    Image(int w, int h, uint32_t fill = 0) : width(w), height(h), pixels(size_t(w) * size_t(h), fill) {}

    bool empty() const { return pixels.empty(); }
    uint32_t& at(int x, int y) { return pixels[size_t(y) * size_t(width) + size_t(x)]; }
    uint32_t at(int x, int y) const { return pixels[size_t(y) * size_t(width) + size_t(x)]; }
};

// Kopiert src nach dst an (x, y), mit Alpha-Mischung über dem Ziel, außerhalb abgeschnitten.
void blit_alpha(Image& dst, const Image& src, int x, int y);
// Kopiert src skaliert (nächster Nachbar) in das Rechteck (x, y, w, h), mit Alpha-Mischung.
void blit_scaled_alpha(Image& dst, const Image& src, int x, int y, int w, int h);

// Speichert als 32-Bit-BMP (Alpha bleibt erhalten, Betrachter zeigen meist nur RGB).
void save_bmp(const std::string& path, const Image& img);

}  // namespace sacred
