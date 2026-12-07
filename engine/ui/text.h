#pragma once
// Textausgabe der Oberfläche über den Renderer: eine Zeile, umbrochene und ausgerichtete Absätze, Farbmarken
// der Spieltexte. Rechnet in Bildschirmpixeln mit einem Faktor (UiScale::scale); die Schrift wird in
// "virtuelle Größe x Faktor" gerastert (font.h).
//
// Regeln nach dem Original (OpenSacred docs/re/interface.md, "The fonts' pen and the kerning", "The wrapped
// texts' lines (cFontTTF2)"; menus.md "The choice of the hero"; dort belegt, hier übernommen):
//   - Ein Buchstabe rückt um seine ganzzahlige Breite plus ein Pixel vor (Zelle = Breite + 2, ein Pixel
//     weniger vor dem nächsten Buchstaben), ein Leerzeichen um tmHeight / 4, Leerzeichen in Folge zählen einmal.
//   - Umbruch: ein Wort kommt auf die Zeile, solange die Zeile mit ihm schmaler als die Breite bleibt.
//   - Blocksatz: jede umbrochene Zeile außer der letzten eines Absatzes verteilt den freien Platz auf ihre
//     Lücken; die letzte behält einfache Leerzeichen.
//   - Farbmarke "<colorw=AARRGGBB>" färbt das nächste Wort (menus.md: in den Klassenbeschreibungen 1060
//     bis 1067; vermutet, dass das erste Byte Alpha ist).
// Eigene Festlegung: Verlauf von oben nach unten je Buchstabe und Kontur aus acht versetzten Kopien (für die
// goldenen Einträge des Hauptmenüs, menus.md "The main menu").
#include <cstdint>
#include <string>
#include <vector>

#include "ui/font.h"

namespace sacred {

class Renderer;

struct TextStyle {
    FontFace face = FontFace::Antiqua;
    float size = 17;               // Geviert in virtuellen Pixeln (Schrift 1 des Originals: 17)
    uint32_t color = 0xffffffffu;  // 0xAARRGGBB
    uint32_t color_bottom = 0;     // != 0: Verlauf von color (Versalhöhe) nach color_bottom (Grundlinie)
    uint32_t outline = 0;          // != 0: Kontur in dieser Farbe
    float outline_width = 1.5f;    // virtuelle Pixel
    float letter_spacing = 1;      // zusätzlicher Vorschub je Buchstabe in virtuellen Pixeln
    bool literal = false;          // "<...>" ist Text, keine Farbmarke (Namen der Spielstände, "<empty>")
};

enum class TextAlign : uint8_t { Left, Center, Right };

struct TextWord {
    std::string text;
    uint32_t color = 0;  // 0: Farbe des Stils
    float width = 0;     // Bildschirmpixel
};

struct TextLine {
    std::vector<TextWord> words;
    float width = 0;          // Wörter mit einfachen Leerzeichen
    bool justify = false;     // umbrochen (nicht letzte Zeile des Absatzes)
};

class TextPainter {
public:
    explicit TextPainter(FontCache& fonts) : fonts_(fonts) {}

    // Schrift für einen Stil beim Faktor scale.
    GlyphFont& font(const TextStyle& st, float scale);

    // Breite in Bildschirmpixeln (Farbmarken zählen nicht).
    float width(const std::string& utf8, const TextStyle& st, float scale);
    // Zeichnet eine Zeile; (x, baseline) in Bildschirmpixeln, x je nach align links, Mitte oder rechts.
    // r == nullptr: nichts.
    void draw(Renderer* r, const std::string& utf8, const TextStyle& st, float scale, float x, float baseline,
              TextAlign align = TextAlign::Left, float alpha = 1.0f);
    // Deckung derselben Zeile als Bild (weiß, Alpha = Deckung, Farbmarken und Kontur entfallen), Glyphen auf
    // dieselben Pixel gesetzt wie draw; *ox, *oy: linke obere Ecke in Bildschirmpixeln. Leer ohne sichtbare Glyphe.
    Image mask(const std::string& utf8, const TextStyle& st, float scale, float x, float baseline, TextAlign align,
               int* ox, int* oy);

    // Umbruch auf max_width Bildschirmpixel; Zeilenumbrüche im Text beenden einen Absatz.
    std::vector<TextLine> wrap(const std::string& utf8, const TextStyle& st, float scale, float max_width);
    // Zeichnet umbrochene Zeilen ab der ersten Grundlinie, line_step Bildschirmpixel Abstand.
    void draw_lines(Renderer* r, const std::vector<TextLine>& lines, const TextStyle& st, float scale, float x,
                    float first_baseline, float line_step, float max_width, bool justify, float alpha = 1.0f);

private:
    float word_width(GlyphFont& f, const std::string& w, float spacing);
    void draw_run(Renderer& r, GlyphFont& f, const std::string& s, const TextStyle& st, uint32_t color,
                  uint32_t color_bottom, float x, float baseline, float spacing, float dx, float dy);

    FontCache& fonts_;
};

// Entfernt Farbmarken "<...>" (für Breiten und Tests).
std::string strip_tags(const std::string& s);

}  // namespace sacred
