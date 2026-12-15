#pragma once
// Grundlage der Oberfläche (Meilenstein 10): Eingabe, Abbildung der virtuellen 1024x768 auf den Bildschirm
// (gfx/viewport.h UiScale), Zeichenhilfen für Flächen, Bilder, Stücke der Interface-Bildtabelle und Text.
//
// Sofortmodus: jeder Bildschirm ruft je Bild seine Bausteine auf (widgets.h), die zugleich Eingabe auswerten
// und zeichnen. Ohne Renderer (nullptr) laufen nur Eingabe und Zustand, so testet tests/test_ui.cpp den
// Ablauf ohne Fenster.
//
// Koordinaten: Bausteine nennen Rechtecke in virtuellen Pixeln des 1024x768-Rechtecks und einen Anker
// (Vorgabe Mitte: das Rechteck sitzt mittig auf dem Bildschirm). Treffer werden auf dem Bildschirm geprüft
// (Rechteck über UiScale::place), damit jeder Anker richtig trifft.
#include <cstdint>
#include <map>
#include <string>

#include "gfx/types.h"
#include "gfx/viewport.h"
#include "ui/text.h"

namespace sacred {

class Renderer;
class TextureArchive;

struct UiInput {
    float mouse_x = -1, mouse_y = -1;                                            // Bildschirmpixel; < 0: unbekannt
    bool mouse_down = false;                                                     // linke Taste gehalten
    bool mouse_pressed = false;                                                  // in diesem Bild gedrückt
    bool mouse_released = false;                                                 // in diesem Bild losgelassen
    bool key_up = false, key_down = false, key_left = false, key_right = false;  // Flanken
    bool key_enter = false, key_escape = false;
    bool key_backspace = false, key_delete = false;  // Flanken mit Tastenwiederholung (Eingabefelder)
    std::string typed;                               // in diesem Bild getippte Zeichen, UTF-8 (Eingabefelder, Chat)
    double dt = 0;                                   // Sekunden seit dem letzten Bild
};

// Ein Stück der Interface-Bildtabelle des Originals (VA 0x9ECEB0, Einträge zu 0x54 Byte: u32 Nummer, u32 Art,
// char[36] TGA-Name, ab +0x2C vier f32 links, oben, rechts, unten einschließlich; am 05.12.2026 an der GOG-Exe
// gelesen, belegt). Ein Eintrag mit rechts < links oder unten < oben wird gespiegelt gezeichnet (OpenSacred
// docs/02 §6.7, Absatz über die Bildtabelle); Breite |rechts + 1 - links|, Höhe |unten + 1 - oben|, Textur-
// koordinaten links/256 bis (rechts + 1)/256 + 1/512 (OpenSacred docs/re/interface.md "The images' table at
// run time", dort am Code belegt, hier übernommen).
struct UiPiece {
    int index;
    const char* atlas;  // Name in texture.pak
    float l, t, r, b;
    float width() const;
    float height() const;
};

// Die benutzten Einträge der Tabelle (nur die, die dieses Paket zeichnet) und ihre Atlanten als Texturen.
class UiImages {
public:
    // Lädt die Atlanten aus texture.pak in den Renderer. false, wenn einer fehlt.
    bool load(const TextureArchive& tex, Renderer& r);
    static const UiPiece* piece(int index);
    TextureId atlas(const char* name) const;

private:
    std::map<std::string, TextureId> atlases_;
};

// Platz eines Texts in einem Knopf: Bezugspunkt (x, Grundlinie), Breite, Ausrichtung zum Bezugspunkt.
struct TextSlot {
    float x = 0, baseline = 0, width = 0;
    TextAlign align = TextAlign::Center;
    float alpha = 1.0f;
    Anchor anchor = Anchor::Center;
};

class Ui {
public:
    explicit Ui(FontCache& fonts) : fonts_(fonts), text_(fonts) {}

    // Beginnt ein Bild. r == nullptr: nur Logik.
    void begin(Renderer* r, const UiScale& scale, const UiInput& in);

    Renderer* renderer() const { return r_; }
    const UiScale& scale() const { return scale_; }
    const UiInput& input() const { return in_; }
    FontCache& fonts() { return fonts_; }
    TextPainter& painter() { return text_; }
    void set_images(UiImages* images) { images_ = images; }
    UiImages* images() const { return images_; }

    // Virtuelles Rechteck auf den Bildschirm.
    RectF screen(const RectF& v, Anchor a = Anchor::Center) const { return scale_.place(v, a); }
    // Maus über dem virtuellen Rechteck.
    bool hover(const RectF& v, Anchor a = Anchor::Center) const;
    bool mouse_known() const { return in_.mouse_x >= 0 && in_.mouse_y >= 0; }
    // Maus in virtuellen Koordinaten des mittigen Rechtecks.
    float mouse_vx() const;
    float mouse_vy() const;

    // Knopflogik: aktiver Baustein (Druck begann über ihm) und offene Klappliste.
    int active() const { return active_; }
    void set_active(int id) { active_ = id; }
    int popup() const { return popup_; }
    void set_popup(int id) { popup_ = id; }
    // true, solange eine Klappliste offen ist: andere Bausteine nehmen dann keinen Druck (wie das Original,
    // OpenSacred menus.md: die offene Liste nimmt jeden Druck).
    bool blocked() const { return popup_blocks_; }
    // Ein Druck wurde in diesem Bild verbraucht.
    bool click_used() const { return click_used_; }
    void use_click() { click_used_ = true; }

    // Zeichnen (ohne Renderer wirkungslos).
    void fill(const RectF& v, uint32_t color, Anchor a = Anchor::Center, BlendMode blend = BlendMode::Alpha);
    void image(TextureId tex, const RectI& src, const RectF& v, uint32_t color = 0xffffffffu, Anchor a = Anchor::Center,
               BlendMode blend = BlendMode::Alpha);
    // Stück der Bildtabelle an (x, y), Größe w x h (0: natürliche Größe), gespiegelt wie die Tabelle sagt.
    void piece(int index, float x, float y, float w = 0, float h = 0, uint32_t color = 0xffffffffu,
               BlendMode blend = BlendMode::Alpha);
    void text(const std::string& s, const TextStyle& st, float vx, float vbaseline, TextAlign align = TextAlign::Left,
              float alpha = 1.0f, Anchor a = Anchor::Center);
    // Der Stil, mit dem der Text in max_w passt (text_fit): unverändert, wenn er schon passt.
    TextStyle fitted(const std::string& s, TextStyle st, float max_w);
    // Wie text, aber passt in max_w: erst ohne zusätzliche Laufweite, dann mit kleinerer Schrift (nicht unter 60 %).
    // Für Texte in Knöpfen und Reitern, deren Länge von der Sprache abhängt.
    void text_fit(const std::string& s, const TextStyle& st, const TextSlot& slot);
    // Breite in virtuellen Pixeln (gemessen in der Zielgröße und zurückgerechnet).
    float text_width(const std::string& s, const TextStyle& st);
    // Versalhöhe in virtuellen Pixeln.
    float cap_height(const TextStyle& st);

private:
    FontCache& fonts_;
    TextPainter text_;
    UiImages* images_ = nullptr;
    Renderer* r_ = nullptr;
    UiScale scale_;
    UiInput in_;
    int active_ = 0;
    int popup_ = 0;
    bool popup_blocks_ = false;
    bool click_used_ = false;
};

// Weiche Fläche für Leuchten und Ränder: Alpha fällt zum Rand hin glatt ab, innen voll (Kantenbreite in
// Bruchteilen der halben Größe).
Image make_soft_rect(int w, int h, float edge);

}  // namespace sacred
