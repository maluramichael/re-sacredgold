#pragma once
// Renderer der Engine: eine Schnittstelle, je Plattform zwei Umsetzungen.
//   D3D9Renderer (gfx/d3d9_renderer.cpp): Direct3D 9, d3d9.dll erst zur Laufzeit geladen.
//   MetalRenderer (gfx/metal_renderer.mm): Metal on macOS with an Apple GPU, the counterpart of D3D9Renderer.
//   GlRenderer (gfx/gl_renderer.cpp): OpenGL 3.3 on Linux.
//   SoftRenderer (gfx/soft_renderer.cpp): Software-Rasterer in ein Image, Ausgabe per GDI (Rückfall für
//   Rechner ohne D3D9; macOS: SDL) oder ohne Fenster (Tests, Bildvergleich).
// Alle zeichnen dasselbe Bild (gleiche Pixelmitte, gleiche Abdeckungsregel, gleiche Mischformeln), der
// Test test_gfx vergleicht sie.
//
// Ablauf je Bild:  if (r.begin_frame(farbe)) { draw_...; r.end_frame(); }
// begin_frame gibt false zurück, solange nicht gezeichnet werden kann (Fenster minimiert, D3D-Gerät
// verloren); dann das Bild auslassen und kurz warten.
#include <memory>
#include <string>

#include "gfx/types.h"

namespace re::perf {
class Display;
}

namespace sacred {

struct Image;
class Window;

class Renderer {
public:
    virtual ~Renderer() = default;

    virtual const char* name() const = 0;

    // Ausgabe. width/height: Größe des Bildspeichers (folgt im Fenster- und randlosen Modus der
    // Zeichenfläche des Fensters, im exklusiven Modus dem Bildschirmmodus).
    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual const DisplaySettings& display() const = 0;
    // Wechselt Fenstermodus, Größe und VSync zur Laufzeit, ohne Neustart und ohne Texturen zu verlieren.
    // false: nicht möglich, die vorigen Einstellungen gelten weiter.
    virtual bool apply_display(const DisplaySettings& s) = 0;

    // Texturen. Ein leeres Bild oder ein Fehler gibt 0. update_texture braucht dieselbe Größe.
    virtual TextureId create_texture(const Image& img, TexelFormat fmt = TexelFormat::Argb8888) = 0;
    virtual bool update_texture(TextureId id, const Image& img) = 0;
    virtual void destroy_texture(TextureId id) = 0;
    virtual bool texture_size(TextureId id, int& w, int& h) const = 0;

    // Bild. begin_frame löscht Farbe und Z-Puffer (Z = 1) und setzt Clipping und Filter zurück.
    virtual bool begin_frame(uint32_t clear_color) = 0;
    // false, solange das Gerät verloren ist; holt es zurück, sobald das geht.
    virtual bool ready() { return true; }
    // Zeigt das Bild. capture != nullptr: vorher den Bildspeicher als Image auslesen (Alpha 255), für -shot
    // und Tests.
    virtual void end_frame(Image* capture = nullptr) = 0;

    // Clipping in Bildspeicherpixeln, gilt für alles Folgende. nullptr: ganzer Bildspeicher.
    virtual void set_clip(const RectI* r) = 0;
    virtual void set_filter(TextureFilter f) = 0;

    // Texturrechteck src (Texel) nach dst (Pixel), Texel mal color. tex 0: einfarbiges Rechteck.
    virtual void draw_sprite(TextureId tex, const RectI& src, const RectF& dst, uint32_t color = 0xffffffffu,
                             BlendMode blend = BlendMode::Alpha) = 0;
    // Dreiecksliste (count Ecken, Vielfaches von 3) im Bildschirmraum mit Z. Keine Rückseitenentfernung.
    virtual void draw_triangles(TextureId tex, const Vertex* v, int count, BlendMode blend = BlendMode::Opaque,
                                DepthMode depth = DepthMode::TestWrite) = 0;

    // Erweiterungen für die Welt (Paket game, docs/module-game.md "Integration"). Beide Umsetzungen
    // überschreiben sie; die Vorgaben hier halten fremde Unterklassen übersetzbar.
    //
    // Alphatest wie das Original für Sprites und Modelle (OpenSacred docs/re/drawing.md "Blending": Referenz
    // 0x40, Vergleich GREATER): Pixel, deren Alpha nach Texel mal Eckfarbe ref oder weniger ist, entfallen
    // ganz, auch für den Z-Puffer. begin_frame schaltet ihn aus.
    virtual void set_alpha_test(bool on, uint8_t ref = 0x40) {
        (void)on;
        (void)ref;
    }
    // Texturkoordinaten außerhalb von 0..1 für draw_triangles: wiederholen statt am Rand festhalten. Die Modelle
    // brauchen das (chest.grn legt den Deckel bei v -1..0 ab). Nicht für Seitentexturen. begin_frame schaltet es aus.
    virtual void set_wrap(bool on) { (void)on; }
    // Teilbereich einer Textur ersetzen (img liegt mit der oberen linken Ecke bei x, y und muss ganz
    // hineinpassen). Für Seitentexturen, in denen viele kleine Bilder liegen. false: nicht möglich.
    virtual bool update_texture_region(TextureId id, int x, int y, const Image& img) {
        (void)id;
        (void)x;
        (void)y;
        (void)img;
        return false;
    }
    // Dreiecke mit zwei Texturen: Farbe = tex(u, v) * Eckfarbe, Alpha = mask(u2, v2).Alpha * Eckalpha.
    // Vorgabe: ohne Maske über draw_triangles (Alpha dann aus tex).
    virtual void draw_triangles_masked(TextureId tex, TextureId mask, const Vertex2* v, int count,
                                       BlendMode blend = BlendMode::Alpha, DepthMode depth = DepthMode::Off);
    // Größte Texturkante, die create_texture annimmt.
    virtual int max_texture_size() const { return 2048; }

    // Aus: Zeichenaufrufe bleiben ohne Wirkung, der Bildspeicher behält seinen Stand. Für den kopflosen Lauf, der nur
    // die gespeicherten Bilder braucht. Callers may skip pixel-only work while rasterizes() is false; hit frames and
    // everything the game reads back stay the same.
    virtual void set_raster(bool on) { (void)on; }
    virtual bool rasterizes() const { return true; }

    // Bequemlichkeit, auf den beiden obigen aufgebaut.
    void fill_rect(const RectF& dst, uint32_t color, BlendMode blend = BlendMode::Alpha);
    void draw_texture(TextureId tex, float x, float y, uint32_t color = 0xffffffffu,
                      BlendMode blend = BlendMode::Alpha);

    // Ein ganzes Bild (Software-Prüfansichten) skaliert in den Bildspeicher, Seitenverhältnis gehalten,
    // Ränder bleiben in der Löschfarbe. Gleich groß: Pixel für Pixel. Lädt das Bild bei jedem Aufruf hoch.
    virtual void present_image(const Image& img) = 0;

    // Performance display (re/perf.h), owned by the caller. end_frame counts every frame it shows and draws the display
    // over it after the capture, so no saved picture or recording holds it. nullptr: none.
    void set_overlay(re::perf::Display* overlay) { overlay_ = overlay; }

protected:
    bool overlay_shown() const;  // false: end_frame has nothing to draw
    void draw_overlay();         // inside a frame, after the capture; counts the frame

private:
    re::perf::Display* overlay_ = nullptr;
    TextureId overlay_texture_ = 0;
    uint32_t overlay_revision_ = 0;
    int overlay_width_ = 0, overlay_height_ = 0;
};

// Hardware: the renderer of the graphics card, Direct3D 9 on Windows, Metal on macOS, OpenGL on Linux. Gdi: the
// software renderer.
enum class RendererKind : uint8_t { Auto, Hardware, Gdi };

// "d3d9" or "metal" (both: graphics card), "gdi", "auto" (or empty). Unknown: Auto.
RendererKind parse_renderer_kind(const char* s);

// Legt den Renderer für ein Fenster an und stellt die Ausgabe ein (Fenstermodus, Größe, VSync).
// Auto and Hardware try the graphics card and fall back to the software renderer (no d3d9.dll, no device, no Apple
// GPU, no OpenGL 3.3); the reason is in the log.
std::unique_ptr<Renderer> create_renderer(RendererKind kind, Window& window, const DisplaySettings& s);

// Nur Direct3D 9, nullptr mit Grund in error, wenn es nicht geht.
std::unique_ptr<Renderer> create_d3d9_renderer(Window& window, const DisplaySettings& s, std::string* error);
// Software-Rasterer mit GDI-Ausgabe.
std::unique_ptr<Renderer> create_gdi_renderer(Window& window, const DisplaySettings& s);

// true, wenn d3d9.dll geladen werden kann und Direct3DCreate9 ein Objekt liefert (kein Gerät angelegt).
bool d3d9_available();

// The same for Metal (macOS, gfx/metal_renderer.mm).
std::unique_ptr<Renderer> create_metal_renderer(Window& window, const DisplaySettings& s, std::string* error);
bool metal_available();

// The same for OpenGL 3.3 (Linux, gfx/gl_renderer.cpp).
std::unique_ptr<Renderer> create_gl_renderer(Window& window, const DisplaySettings& s, std::string* error);
bool gl_available();

// The one of the three that belongs to this system.
std::unique_ptr<Renderer> create_hardware_renderer(Window& window, const DisplaySettings& s, std::string* error);
bool hardware_renderer_available();

}  // namespace sacred
