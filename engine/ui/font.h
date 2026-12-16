#pragma once
// TrueType-Schriften der Oberfläche (Meilenstein 10): font/ANTQS__.TTF ("AntiquaSSK") und font/CAROLING.TTF
// ("Carolingia"), über GDI in Texturseiten gerastert.
//
// Herkunft:
//   - Das Original rastert beide Schriften über GDI in Seiten zu 256 x 256 (OpenSacred docs/02 §11).
//     Seine Schrifttabelle bei VA 0xA1CDB4 (7 Einträge zu 0x44 Byte: char[32] Name, bei +0x40 u16 Größe in
//     Punkt, u8 AA, u8 FF) am 05.12.2026 an der GOG-Exe gelesen (belegt): 1 AntiquaSSK 13, 2 Carolingia 12,
//     3 AntiquaSSK 16, 4 Carolingia 20, 5 Carolingia 16, 6 Carolingia 18, 7 AntiquaSSK 8, alle AA 1 FF 1.
//   - Pixelgröße des Gevierts = MulDiv(Punkt, 96, 72), Gewicht 400, geglättet; Zeilenhöhe = tmHeight; ein
//     Leerzeichen ist tmHeight / 4 breit; jeder Buchstabe rückt um seine Breite (GetTextExtentPoint32) plus
//     ein Pixel vor, Unterschneidung (kern) wendet das Original nicht an (OpenSacred docs/re/interface.md,
//     "The fonts' pen and the kerning", "The wrapped texts' lines"; dort am Code und an Bildern belegt, hier
//     übernommen, also vermutet).
//   - texture.pak enthält FONT_SYSTEM.TGA (Satz 19, Bitmap-Schrift 8 x 10, Codepage 437, laut OpenSacred
//     questbook.md die Systemschrift des Originals) und FONT_TTF01..32.TGA (Sätze 20 bis 51). Belegt
//     (05.12.2026, tests/test_ui.cpp): FONT_TTF01..32 sind 32 einfarbige Platzhalter (alle 65.536 Texel
//     0xFCCC); die Glyphen entstehen erst zur Laufzeit. Die Engine rastert deshalb selbst.
//
//   - Rastern belegt an der Exe (06.12.2026, docs/module-ui.md "Schriften"): cFontTTF zeichnet jede Glyphe mit
//     DrawTextA weiß auf Schwarz in eine 32-bpp-Fläche, ab (1, 1), Gewicht 500, ANTIALIASED_QUALITY; Deckung
//     4 Bit (0x64BAE0), Zelle mit 1 Pixel Rand, Quad gw+1 breit, UV mit halbem Texel Versatz, lineare Filterung.
// Eigene Festlegung: Glyphen werden in der Zielgröße gerastert (virtuelle Größe x Oberflächenfaktor), nicht
// hochskaliert, damit Text in 4K scharf ist. Seiten zu 1024 x 1024, Glyphen werden beim ersten Gebrauch
// nachgerastert. AddFontResourceExA mit FR_PRIVATE (ab Windows 2000): die Schriften sind nur für diesen
// Prozess sichtbar und werden nicht installiert.
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/image.h"
#include "gfx/types.h"

namespace sacred {

class Renderer;

enum class FontFace : uint8_t { Antiqua, Carolingia };

const char* font_face_name(FontFace f);  // GDI-Name: "AntiquaSSK", "Carolingia"
const char* font_face_file(FontFace f);  // "font/ANTQS__.TTF", "font/CAROLING.TTF"

// Pixelgröße des Gevierts eines Eintrags der Schrifttabelle (1..7), MulDiv(Punkt, 96, 72).
int original_font_pixels(int table_entry);
FontFace original_font_face(int table_entry);

// Meldet die TTF-Dateien für diesen Prozess bei GDI an (FR_PRIVATE) und beim Zerstören wieder ab.
class FontLibrary {
public:
    FontLibrary() = default;
    ~FontLibrary();
    FontLibrary(const FontLibrary&) = delete;
    FontLibrary& operator=(const FontLibrary&) = delete;

    // false, wenn GDI die Datei nicht annimmt.
    bool add(const std::string& ttf_path);
    size_t count() const { return files_.size(); }

private:
    std::vector<std::string> files_;
};

struct Glyph {
    uint32_t codepoint = 0;
    int page = -1;  // -1: nichts zu zeichnen (Leerzeichen, leere Glyphe)
    RectI src;      // Texel in der Seite
    int off_x = 0;  // linke obere Ecke relativ zum Stift auf der Grundlinie
    int off_y = 0;
    int advance = 0;  // GetTextExtentPoint32, ganze Pixel
};

// Eine Schrift in einer Pixelgröße. Rastert über GetGlyphOutlineW (GGO_GRAY4_BITMAP, gehintet, 17 Stufen)
// und legt die Deckung als Alpha weißer Texel in die Seiten.
class GlyphFont {
public:
    // Wirft, wenn GDI die Schrift nicht anlegen kann. Ist der Name nicht angemeldet, ersetzt GDI ihn
    // durch eine andere Schrift; face_found() meldet das.
    GlyphFont(FontFace face, int pixel_em);
    ~GlyphFont();
    GlyphFont(const GlyphFont&) = delete;
    GlyphFont& operator=(const GlyphFont&) = delete;

    FontFace face() const { return face_; }
    int pixel_em() const { return em_; }
    bool face_found() const { return face_found_; }
    int ascent() const { return ascent_; }
    int descent() const { return descent_; }
    int line_height() const { return height_; }      // tmHeight
    int space_width() const { return height_ / 4; }  // wie das Original (tmHeight >> 2)
    int cap_height() const { return cap_height_; }   // Höhe des "H" über der Grundlinie, gemessen

    const Glyph& glyph(uint32_t cp);

    // Seiten (für die Textur und Tests).
    size_t page_count() const { return pages_.size(); }
    const Image& page(size_t i) const { return pages_[i].img; }
    // Lädt neue oder geänderte Seiten in den Renderer, gibt die Textur einer Seite.
    TextureId texture(Renderer& r, int page);
    // Vergisst Texturen (Renderer gewechselt); werden beim nächsten Zeichnen neu angelegt.
    void drop_textures(Renderer& r);

private:
    struct Page {
        Image img;
        int shelf_x = 0, shelf_y = 0, shelf_h = 0;
        TextureId tex = 0;
        bool dirty = true;
    };
    void rasterize(uint32_t cp, Glyph* g);
    bool place(int w, int h, int* page, int* x, int* y);
    // Gemeinsam für beide Rasterer: Versalhöhe aus dem "H" messen, fertige Zelle (4 Bit Deckung) in eine Seite legen.
    void measure_cap_height();
    void store_glyph(Glyph* g, const std::vector<uint8_t>& cell4, int gw, int gh);

    FontFace face_;
    int em_ = 0;
    bool face_found_ = false;
    int ascent_ = 0, descent_ = 0, height_ = 0, cap_height_ = 0;
    void* dc_ = nullptr;    // HDC
    void* font_ = nullptr;  // HFONT
    void* old_font_ = nullptr;
    std::unordered_map<uint32_t, Glyph> glyphs_;
    std::vector<Page> pages_;
};

// Schriften nach (Schnitt, Pixelgröße), angelegt beim ersten Gebrauch.
class FontCache {
public:
    GlyphFont& get(FontFace face, int pixel_em);
    // Alle Schriften verwerfen (z. B. nach einem Wechsel des Oberflächenfaktors), Texturen freigeben.
    void clear(Renderer* r);
    size_t size() const { return fonts_.size(); }

private:
    std::map<std::pair<int, int>, std::unique_ptr<GlyphFont>> fonts_;
};

// Rastern wie cFontTTF der Exe (font.cpp): 4-Bit-Deckung eines weißen GDI-Pixels (0x64BAE0) und das Glyphenbild,
// wie es das Original mit linearer Filterung und halbem Texel Versatz zeigt (0x64C4EF); cell4: (gw+2) x (gh+2).
int glyph_alpha4(uint32_t rgb);
Image original_glyph(const std::vector<uint8_t>& cell4, int gw, int gh);

// UTF-8 nach Codepunkt, rückt i vor; ungültige Folgen geben U+FFFD.
uint32_t next_codepoint(const std::string& s, size_t& i);

}  // namespace sacred
