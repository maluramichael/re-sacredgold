#pragma once
// Figuren der Heldenwahl: Granny-Modelle der Klassen auf den Sockeln des Hintergrundbilds, mit eigener
// Kamera, drehend in ihrer Standbewegung (Meilenstein 10).
//
// Herkunft:
//   - Tabelle der GOG-Exe bei VA 0x9E3248, 8 Einträge zu 0x50 Byte in Bildschirmreihenfolge, am 05.12.2026
//     an der Exe gelesen (belegt): +0x00 Klasse, +0x04 acht Item-Typen, +0x24 Lage (x, y, z) und Drehung in
//     Grad, +0x34 drei ungelesene f32, +0x40 Fenster (links, oben, Breite, Höhe) in Pixeln von 1024x768.
//     Aufbau nach OpenSacred docs/02-data-formats.md §6.8 und docs/re/equipment.md "The choice of the hero's
//     figures"; die Werte stehen unten unverändert.
//   - Kamera (OpenSacred equipment.md, dort am Code 0x6F50B0 belegt): Auge 100 vom Ursprung, Neigung
//     -0,0592 rad, Blick zum Ursprung, Z oben, waagerecht 69,7°, senkrecht 0,75 davon, Nahebene 10. Welt:
//     Z oben, X nach rechts, Y zur Kamera; Drehung 0 = Modell-+X zur Kamera, wachsend zur linken
//     Bildschirmseite. Nachgerechnet: die Füße des Gladiators (-100, -82,5, -59) fallen auf (101, 663) wie dort.
//   - Bewegungsplatz je Figur (equipment.md, gesehen): Gladiator 3, Seraphim 2, Dämonin 2, Zwerg 13,
//     Waldelfe 8, Kampfmagier 5, Dunkelelfe 22, Vampirin 16.
//   - Das Hintergrundbild des ersten Spiels (GUI_CHAR_01..12) hat sechs Felsen statt acht Sockel; dafür
//     gibt es keine Tabelle in der Exe 2.28. Die sechs Lagen dort sind eigene Schätzung (Füße auf die
//     Felsoberkanten des Bildes, Tiefe aus den Sockeln der Tabelle oben gemittelt), vermutet.
//   - Schauausrüstung: die acht Item-Typen der Tabelle (+0x04) kommen nach 0x70C710 in die Plätze 13, 12, 1, keinen,
//     0, 4, 2 und 17. Wie ein Teil sitzt und welche Standardteile ein leerer Platz bekommt, steht in
//     model/outfit.h (gemeinsam mit der Welt).
#include <array>
#include <memory>
#include <string>
#include <vector>

#include "gfx/types.h"
#include "model/math3d.h"
#include "model/outfit.h"

namespace sacred {

class ModelPak;
class ModelInstance;
class TextureLookup;
class ItemTable;
class RenderTarget;

struct FigureDef {
    uint32_t hero_class = 0;  // Kreatur- und Items.pak-Nummer der Klasse (1 Seraphim ... 9 Dämonin)
    Vec3 position;            // Welt des Originals (X rechts, Y zur Kamera, Z oben)
    float turn_deg = 0;
    RectF window;  // Trefferfenster in virtuellen Pixeln
    int motion_slot = 1;
    std::array<uint32_t, 8> items{};  // Item-Typen der Tabelle (+0x04..+0x20), 0 = leer
    // Gespeicherter Held (Charakterliste): die ganze Ausrüstung je Platz statt der acht Typen der Tabelle.
    bool full_outfit = false;
    OutfitSlots outfit{};
    int motion_fallback = 0;  // Bewegungsplatz, wenn dem Modell motion_slot fehlt
};

// Die acht Figuren der Tabelle 0x9E3248 (Sockel von GUI_UW_CHAR_01..12).
std::vector<FigureDef> figures_gold();
// Sechs Figuren des ersten Spiels (Felsen von GUI_CHAR_01..12), eigene Schätzung.
std::vector<FigureDef> figures_sacred();

// Texte und Töne je Klasse (OpenSacred menus.md "The choice of the hero", "The sound"):
// Beschreibung res:1060 bis 1067, Vorgabename UI_DEFAULT_<KLASSE>, Vorstellung beim Verweilen der Maus.
uint32_t class_description_number(uint32_t hero_class);
const char* class_default_name_key(uint32_t hero_class);
uint32_t class_intro_sound(uint32_t hero_class);

// Kamera der Figuren.
struct FigureCamera {
    static constexpr float kPitch = -0.0592f;
    static constexpr float kDistance = 100.0f;
    static constexpr float kAngleDeg = 69.7f;
    static constexpr float kNear = 10.0f;
    // Verhältnis der Tangens beider Winkel: Breite/Höhe des Zielbilds, damit die Abbildung bei 4:3-Ausgabe
    // der des Originals gleicht (waagerecht 69,7°, senkrecht 0,75 x 69,7°, nicht seitenrichtig).
    static float target_aspect();
    // Punkt der Welt des Originals in virtuelle 1024x768.
    static void project(Vec3 p, float* sx, float* sy);
    // Umkehrung für einen Fußpunkt auf dem Bildschirm in der Tiefe y.
    static Vec3 unproject(float sx, float sy, float depth_y);
};

class HeroFigures {
public:
    // Lädt die Modelle der Klassen (Items.pak-Satz der Klasse nennt das GRN) und ihre Standbewegung.
    // Fehlende Modelle werden übersprungen (Log).
    HeroFigures(const ModelPak& models, TextureLookup& textures, const ItemTable& items, std::vector<FigureDef> defs);
    ~HeroFigures();
    void load_pieces(const ItemTable& items);

    const std::vector<FigureDef>& defs() const { return defs_; }
    size_t loaded() const;
    void update(double seconds);
    // Zeichnet jede Figur in lit oder dark (je nach lit_flag); beide Ziele vorher leeren.
    // Nur die Zeilen y mit y % row_step == row_start (Fäden teilen sich das Bild, das Ergebnis bleibt gleich). Die
    // erste Zeichnung füllt den Texturspeicher und muss allein laufen (warm()).
    void render(RenderTarget& rt, const std::vector<bool>& lit_flag, int row_start = 0, int row_step = 1);
    bool warm() const;

private:
    const ModelPak& models_;
    TextureLookup& textures_;
    std::vector<FigureDef> defs_;
    std::vector<std::unique_ptr<ModelInstance>> instances_;
    // Zubehör je Figur: Modell und Anheftung.
    struct Piece {
        std::unique_ptr<ModelInstance> model;
        Mounting mount;
        ItemEffect effect;
        Image layer;  // Unterlage des Effekts, je update neu
    };
    std::vector<std::vector<Piece>> pieces_;
    double time_ = 0;
    bool warm_ = false;
    uint64_t warm_evictions_ = 0;                     // of the textures at that time
    std::vector<std::shared_ptr<const Image>> held_;  // images the models point to
    const Image* hold(uint32_t texture);
};

}  // namespace sacred
