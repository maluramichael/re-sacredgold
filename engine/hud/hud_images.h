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
// die Künste der acht Heldenvorlagen. kind 1 Zauber, 2 Waffenkunst (HeroArt::kind). {0, 0, 0}: unbekannt.
struct ArtImages {
    int grey = 0, pale = 0, vivid = 0;
};
ArtImages art_images(uint32_t kind, uint32_t id);

// Bildnis der Klasse (0x435D30 laut interface.md "The portraits' column"): 1 Seraphim 1255, 2 Gladiator 1257,
// 3 Kampfmagier 1256, 4 Dunkelelf 1260, 5 Waldelfe 1261, 6/7 Vampirin 1259, 8 Zwerg 1438, 9 Dämonin 1437.
int portrait_image(int hero_class);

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
                        uint32_t color = 0xffffffffu);
// Ganze Textur als Viereck mit vier virtuellen Ecken (oben links, oben rechts, unten rechts, unten links).
void draw_texture_quad(Ui& ui, TextureId tex, const float (&x)[4], const float (&y)[4], Anchor a,
                       uint32_t color = 0xffffffffu, BlendMode blend = BlendMode::Alpha);
// Einfarbige Fläche mit Anker.
void fill_rect(Ui& ui, RectF dst, Anchor a, uint32_t color);

}  // namespace sacred::hud
