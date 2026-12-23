#pragma once
// Bilder der Spieloberfläche (Paket hud, docs/module-hud.md): Stücke der Interface-Bildtabelle des Originals
// (VA 0x9ECEB0, Einträge zu 0x54 Byte, siehe engine/ui/ui.h UiPiece), Atlanten aus texture.pak, und Zeichenhilfen
// mit Anker (Leiste unten, Bildnisspalte oben rechts, Fenster an ihren Ecken; gfx/viewport.h Anchor).
//
// Die Einträge dieser Tabelle sind am 05.12.2026 an der GOG-Exe 2.28 gelesen (belegt; Zahlen unverändert).
// Welche Stücke wo stehen, folgt OpenSacred docs/re/interface.md, inventory.md und character.md (dort am Code
// belegt und an Bildern des Originals gemessen; hier übernommen, also vermutet, soweit docs/module-hud.md nichts
// anderes sagt).
#include <cstdint>
#include <map>
#include <string>

#include "gfx/types.h"
#include "gfx/viewport.h"
#include "ui/text.h"

namespace sacred {
class Renderer;
class TextureArchive;
class Ui;
}  // namespace sacred

namespace sacred::hud {

struct HudPiece {
    int index;
    const char* atlas;  // Name in texture.pak
    float l, t, r, b;   // einschließlich; r < l oder b < t: gespiegelt
    float width() const { return r >= l ? r - l + 1 : l - r + 1; }
    float height() const { return b >= t ? b - t + 1 : t - b + 1; }
};

// Eintrag der Tabelle, nullptr wenn er hier fehlt.
const HudPiece* hud_piece(int index);
// Alle Einträge (Tests, Laden).
const HudPiece* hud_pieces(size_t* count);

// Drei Bilder einer Kampfkunst oder eines Zaubers (Satz +0x30 grau, +0x34 blass, +0x38 kräftig; OpenSacred
// docs/re/arts.md, Tabellen der Exe 0x952A38 Zauber, 0x94FDB0 Waffenkünste, die Bildnummern selbst gelesen) für
// alle Künste der Helden (rules/arts.h). kind 1 Zauber, 2 Waffenkunst (HeroArt::kind). {0, 0, 0}: unbekannt.
struct ArtImages {
    int grey = 0, pale = 0, vivid = 0;
};
ArtImages art_images(uint32_t kind, uint32_t id);
// The symbol of a combo (0..3), by its records at 0x955348 (+0x24..+0x2C).
ArtImages combo_images(int index);
// The round symbol of a combo on its page and on the pointer (a whole texture of 64 x 64).
std::string combo_symbol(int index);

// Bildnis der Klasse (0x435D30 laut interface.md "The portraits' column"): 1 Seraphim 1255, 2 Gladiator 1257,
// 3 Kampfmagier 1256, 4 Dunkelelf 1260, 5 Waldelfe 1261, 6/7 Vampirin 1259, 8 Zwerg 1438, 9 Dämonin 1437.
int portrait_image(int hero_class);
// Bildnis eines Händlers nach dem Typ seiner Kreatur (0x4345C0).
int merchant_portrait(int creature_type);

// Zeichen über einer Kreatur mit Gespräch: Bild und Färbung zum Symbol ihres Dialogs (0x4090D0, Sprungtabelle
// 0x409BC8). texture nullptr: nichts (8, 13, 126 und die Zeichen der Stadtleute ab 0x40, die es nur mit Alt gibt).
struct TalkIconImage {
    const char* texture = nullptr;
    uint32_t color = 0;
};
TalkIconImage talk_icon_image(int icon);
// Grauwert, mit dem dasselbe Bild ein zweites Mal addiert wird: (sin(ms * 0,005) + 1) * 127, ms je Kreatur um 100
// mal ihre Kennung versetzt (0x4097A5 und 0x409B34, 0x599FB2).
uint32_t talk_icon_pulse(double seconds, uint32_t creature_id);

// Atlanten und einzelne Texturen der Oberfläche im Renderer.
class HudImages {
public:
    // Lädt alle Atlanten der Tabelle und die Einzeltexturen (Tag-und-Nacht-Scheibe, Mauszeiger).
    // Fehlende werden übersprungen; missing() zählt sie.
    void load(const TextureArchive& tex, Renderer& r);
    void release(Renderer& r);
    TextureId atlas(const std::string& name) const;
    int missing() const { return missing_; }

    static constexpr const char* kDayNightDisc = "GUI_DAYNIGHTDISC.TGA";
    static constexpr const char* kDayNightAlpha = "GUI_DAYNIGHTALPHA.TGA";
    static constexpr const char* kMouseMain = "MOUSE_MAIN.TGA";

private:
    std::map<std::string, TextureId> atlases_;  // Name in Großbuchstaben
    int missing_ = 0;
};

// Spiegeln beim Zeichnen (zusätzlich zu dem, was die Tabelle selbst sagt).
enum Flip : uint8_t { kFlipNone = 0, kFlipX = 1, kFlipY = 2 };

// Stück an das virtuelle Rechteck dst (Breite/Höhe 0: natürliche Größe) mit Anker a.
void draw_piece(Ui& ui, const HudImages& img, int index, RectF dst, Anchor a, uint32_t color = 0xffffffffu,
                BlendMode blend = BlendMode::Alpha, uint8_t flip = kFlipNone);
// Ausschnitt (sx, sy, sw, sh in Pixeln des Stücks, von seiner oberen linken Ecke) an dst.
void draw_piece_part(Ui& ui, const HudImages& img, int index, float sx, float sy, float sw, float sh, RectF dst,
                     Anchor a, uint32_t color = 0xffffffffu);
// Gedrehtes Stück: Mittelpunkt (cx, cy) virtuell, gedreht um angle (Bogenmaß, im Uhrzeigersinn auf dem Schirm).
void draw_piece_rotated(Ui& ui, const HudImages& img, int index, float cx, float cy, float angle, Anchor a,
                        uint32_t color = 0xffffffffu, float crop_w = 0);
// Ganze Textur als Viereck mit vier virtuellen Ecken (oben links, oben rechts, unten rechts, unten links).
void draw_texture_quad(Ui& ui, TextureId tex, const float (&x)[4], const float (&y)[4], Anchor a,
                       uint32_t color = 0xffffffffu, BlendMode blend = BlendMode::Alpha);
// Einfarbige Fläche mit Anker.
void fill_rect(Ui& ui, RectF dst, Anchor a, uint32_t color);
// Glatte Leiste (Röhre, Bild 22) als Rahmen: waagerecht von (x, y) nach rechts bzw. senkrecht von (x, y) nach unten,
// jeweils bar.w bzw. bar.h lang, bar.x/bar.y ist die Mitte der Leiste quer dazu (die Dicke ist kBarThick). Aus gleichen
// Stücken ohne Stufen und Lücken; die Leisten des Originals sind verschieden hoch und sitzen versetzt.
constexpr float kBarThick = 11.0f;
void draw_bar_h(Ui& ui, const HudImages& img, const RectF& bar, Anchor a);
void draw_bar_v(Ui& ui, const HudImages& img, const RectF& bar, Anchor a);
// Reiter (Bild 108) an r mit dem Text mittig in der Pille: senkrecht auf deren Mitte, und was zu lang ist, wird
// schmaler gesetzt (deutsche Texte), statt über den Rand zu laufen. Aktiv hell, sonst gedämpft.
struct Tab {
    std::string label;
    TextStyle style;
    bool active = false;
    Anchor anchor = Anchor::Center;
};
void draw_tab(Ui& ui, const HudImages& img, const RectF& r, const Tab& tab);

}  // namespace sacred::hud
