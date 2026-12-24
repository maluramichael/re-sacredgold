#pragma once
// Software-Rasterer hinter der Renderer-Schnittstelle. Zeichnet in ein Image (0xAARRGGBB) mit Z-Puffer.
// Mit Fenster: Ausgabe per GDI (StretchDIBits) als Rückfall für Rechner ohne Direct3D 9.
// Ohne Fenster: feste Größe, für Tests und als Bezug für den Bildvergleich mit dem D3D9-Pfad.
//
// Regeln (gleich im D3D9-Pfad, dort von der Grafikkarte erfüllt):
//   Pixelmitte bei (x + 0,5, y + 0,5). Ein Pixel gehört zum Dreieck, wenn seine Mitte innen liegt; liegt
//   sie genau auf einer Kante, nur bei oberen und linken Kanten (Top-Left-Regel wie Direct3D 9/10), so
//   wird bei zwei Dreiecken eines Rechtecks kein Pixel doppelt gemischt.
//   Texel-Abtastung: Point nimmt den Texel unter (u * breite, v * höhe), Linear mischt die vier
//   Nachbarn um (u * breite - 0,5, v * höhe - 0,5). Ränder werden festgehalten (Clamp).
//   Farbe = Texel * Eckfarbe / 255 je Kanal. Ergebnis-Alpha im Bildspeicher ist immer 255.
#include <vector>

#include "core/image.h"
#include "gfx/renderer.h"

namespace sacred {

class SoftRenderer : public Renderer {
public:
    // Ohne Fenster, Bildspeicher width x height.
    SoftRenderer(int width, int height);
    // Mit Fenster: Bildspeicher folgt der Zeichenfläche, end_frame gibt per GDI aus.
    SoftRenderer(Window& window, const DisplaySettings& s);

    const char* name() const override { return window_ ? "GDI" : "Software"; }
    int width() const override { return target_.width; }
    int height() const override { return target_.height; }
    const DisplaySettings& display() const override { return display_; }
    bool apply_display(const DisplaySettings& s) override;

    TextureId create_texture(const Image& img, TexelFormat fmt = TexelFormat::Argb8888) override;
    bool update_texture(TextureId id, const Image& img) override;
    void destroy_texture(TextureId id) override;
    bool texture_size(TextureId id, int& w, int& h) const override;

    bool begin_frame(uint32_t clear_color) override;
    void end_frame(Image* capture = nullptr) override;
    void set_clip(const RectI* r) override;
    void set_filter(TextureFilter f) override { filter_ = f; }
    void draw_sprite(TextureId tex, const RectI& src, const RectF& dst, uint32_t color = 0xffffffffu,
                     BlendMode blend = BlendMode::Alpha) override;
    void draw_triangles(TextureId tex, const Vertex* v, int count, BlendMode blend = BlendMode::Opaque,
                        DepthMode depth = DepthMode::TestWrite) override;
    void present_image(const Image& img) override;
    void set_wrap(bool on) override { wrap_ = on; }
    void set_raster(bool on) override { raster_ = on; }
    bool rasterizes() const override { return raster_; }
    void set_alpha_test(bool on, uint8_t ref = 0x40) override {
        alpha_test_ = on;
        alpha_ref_ = ref;
    }
    bool update_texture_region(TextureId id, int x, int y, const Image& img) override;
    void draw_triangles_masked(TextureId tex, TextureId mask, const Vertex2* v, int count,
                               BlendMode blend = BlendMode::Alpha, DepthMode depth = DepthMode::Off) override;
    int max_texture_size() const override { return 4096; }

    // Bildspeicher und Z-Puffer (für Tests).
    const Image& target() const { return target_; }
    const std::vector<float>& depth() const { return depth_; }

private:
    struct Tex {
        Image img;
        TexelFormat fmt = TexelFormat::Argb8888;
        bool used = false;
    };
    const Tex* tex(TextureId id) const;
    void resize_target(int w, int h);
    void triangle(const Vertex2& a, const Vertex2& b, const Vertex2& c, const Tex* t, const Tex* mask, BlendMode blend,
                  DepthMode depth);

    Window* window_ = nullptr;
    DisplaySettings display_;
    Image target_;
    std::vector<float> depth_;
    std::vector<Tex> textures_;  // Kennung = Index + 1
    RectI clip_;
    TextureFilter filter_ = TextureFilter::Linear;
    bool alpha_test_ = false;
    bool raster_ = true;
    bool wrap_ = false;
    uint8_t alpha_ref_ = 0x40;
};

// Mischformeln des Software-Pfads, einzeln für Tests. Kanäle 0..255, Ergebnis-Alpha 255.
uint32_t blend_pixel(uint32_t dst, uint32_t src, BlendMode mode);
// Texel mal Farbe je Kanal (ARGB), gerundet.
uint32_t modulate(uint32_t texel, uint32_t color);
// Rundet ein Bild auf 4 Bit je Kanal (wie D3DFMT_A4R4G4B4) und zurück auf 8 Bit (Halbbyte x 17).
void quantize_4444(Image& img);

}  // namespace sacred
