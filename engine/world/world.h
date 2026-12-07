#pragma once
// Welt: alle Archive zusammen, Sektoren nach Bedarf geladen, und die Darstellung eines Ausschnitts in ein
// Image in der festen Schrägansicht des Originals.
//
// Koordinaten (OpenSacred docs/02 §5.3, belegt an den Lagen der Statics in test_world):
//   globale Zelle (cx, cy) = (Sektor x * 64 + c, Sektor y * 64 + r)
//   Weltpixel X = 48 (cx - cy), Y = 24 (cx + cy) ist die Mitte der Raute der Zelle bei Höhe 0;
//   Rautenecken links (-48, 0), oben (0, -24), rechts (48, 0), unten (0, 24), jede Ecke um ihre Höhe angehoben.
//   Die Kamera ist der Weltpixel in der Bildmitte.
//
// Zeichenfolge (OpenSacred docs/re/drawing.md "The rows", "The liquid cells", "Buildings: masks and
// layers", "The statics' shadows" und docs/02 §6.1):
//   1. Zeilen der Rauten von oben (cx + cy aufsteigend), jede von links nach rechts (cx aufsteigend):
//      Bodenviereck jeder Zelle; dabei werden die Statics jeder Zellkette in fünf Listen einsortiert.
//   2. Bodenauflagen (Floor.PAK) aller Zellen in derselben Reihenfolge.
//   3. Miniaturen der Liste 0 in Flüssigkeitszellen, dann die Flüssigkeitsoberflächen.
//   4. Listen 0 bis 4, jede in Einfügereihenfolge, ohne Tiefentest.
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "assets/texture.h"
#include "core/image.h"
#include "world/objects.h"
#include "world/sectors.h"
#include "world/tables.h"
#include "world/texture_cache.h"

namespace sacred {

class Vfs;

// Alle Dateien, die die Welt braucht. Öffnen liest tiles.pak, mixed.pak, Items.pak und sectors.keyx ganz
// (zusammen etwa 30 MB, danach knapp 10 MB im Speicher) und die 25.535 Texturköpfe.
struct WorldData {
    explicit WorldData(const Vfs& vfs);

    SectorArchive sectors;
    StaticArchive statics;
    FloorArchive floors;
    TileTable tiles;
    SpriteTable sprites;
    ItemTypes items;
    TextureArchive textures;
    int shadow_atlas = -1;  // SHADOW_TREE00.TGA (texture.pak 14942 laut OpenSacred docs/02 §6.1)
};

// Ein geladener Sektor mit den Ketten seiner Zellen (Bodenauflagen und Statics der Lage 0 in Kettenfolge).
struct LoadedSector {
    Sector sector;
    std::vector<uint32_t> floor_start;  // 4.097 Einträge, Zellindex -> erster in floors
    std::vector<FloorPatch> floors;
    std::vector<uint32_t> static_start;  // 4.097 Einträge
    std::vector<StaticObject> statics;
};

LoadedSector load_sector(const WorldData& world, const SectorKey& key);

// Zeichenlisten der Statics (OpenSacred docs/02 §6.1, "How the original draws the statics").
enum class DrawList : int { Underlay = 0, Shadows = 1, Underlay2 = 2, Main = 3, Top = 4 };

// Liste eines Statics nach seinen Typflags; -1, wenn es nicht gezeichnet wird (Flags & 0x290).
int static_draw_list(const StaticObject& s, const StaticItemType& type);
// Ob das Static einen eigenen Schatten in Liste 1 bekommt (Typbit 0x10000, ohne Flag 0x800, Maske 1).
bool static_shadow_in_list1(const StaticObject& s, const StaticItemType& type);

// Mittelpunkt der Raute der Zelle in Weltpixeln. Der Weltpunkt (48 (cx - cy), 24 (cx + cy)) der Statics ist die
// obere Ecke der Raute, ihre Mitte liegt 24 Zeilen darunter (Kapelle gegen das Orakel, docs/module-world.md "Lage
// der Rauten").
inline double cell_world_x(double cx, double cy) {
    return 48.0 * (cx - cy);
}
inline double cell_world_y(double cx, double cy) {
    return 24.0 * (cx + cy) + 24.0;
}

// Ecken der Rauten um die Mitte (links, oben, rechts, unten) wie das Original (cWorldView_updateViewMetrics 0x624A00,
// Konstanten +-48,2 und +-24,2 bei 0x8920C4 bis 0x8920D0), Teilung an der senkrechten Diagonale.
constexpr float kDiamondX[4] = {-48.1875f, 0.0f, 48.1875f, 0.0f};
constexpr float kDiamondY[4] = {0.0f, -24.1875f, 0.0f, 24.1875f};
// Direct3D 7 tastet an den ganzzahligen Bildpunkten ab, unsere Renderer in der Mitte des Pixels: das halbe Pixel
// kommt zu den Ecken der Rauten dazu, knapp darunter, damit kein Abtastpunkt auf eine Texelgrenze fällt (gegen das
// Orakel gemessen am Pflaster vor der Kapelle, docs/module-world.md "Lage der Rauten").
constexpr float kD3d7Pixel = 0.5f;

// Material der Flüssigkeiten (OpenSacred docs/02 §5.2 "Liquid materials", Tabelle aus dem Client 0x4189DF).
struct LiquidMaterial {
    const char* series;
    int frames;
    int alpha_factor;  // Eckalpha = Betthöhe * Faktor, auf 0..255 gehalten
};
const LiquidMaterial& liquid_material(int index);  // 0..13, außerhalb Material 0

struct RenderStats {
    int ground_cells = 0, floor_patches = 0, liquid_cells = 0;
    int sprites = 0, miniatures = 0, shadows = 0;
    int list_counts[5] = {};
    int missing_sprites = 0;
    int sectors_loaded = 0;
};

class WorldRenderer {
public:
    explicit WorldRenderer(const WorldData& world, size_t texture_budget = 192u << 20);

    // Zeichnet den Ausschnitt um (cam_x, cam_y) in Weltpixeln. zoom 1 = ein Texel je Pixel wie im Original;
    // time_s treibt die Bildfolge der Flüssigkeiten.
    void render(Image& dst, double cam_x, double cam_y, double time_s, double zoom = 1.0);

    const RenderStats& stats() const { return stats_; }
    // Geladener Sektor (x, y) oder nullptr, wenn es ihn nicht gibt.
    const LoadedSector* sector(int x, int y);

    // Schalter für die Prüfansicht.
    bool draw_floors = true, draw_statics = true, draw_shadows = true, draw_liquids = true;
    uint32_t background = 0xFF000000u;  // wo kein Sektor liegt

private:
    struct Entry {
        const StaticObject* object;
        const StaticItemType* type;
        uint8_t kind;  // 1 Sprite, 2 Miniatur, 8 Schatten (Liste 1), 0x11 Sprite mit Schatten davor
    };
    struct CellRef {
        int cx, cy;
        const LoadedSector* sector;
        const Cell* cell;
    };

    const Cell* cell_at(int cx, int cy, const LoadedSector** owner);
    bool building_admits(const CellRef& ref, const StaticObject& s, const StaticItemType& type);
    void draw_ground(Image& dst, const CellRef& ref);
    void draw_floor(Image& dst, const CellRef& ref, const FloorPatch& f);
    void draw_liquid(Image& dst, const CellRef& ref, double time_s);
    void draw_entry(Image& dst, const Entry& e);
    void draw_sprite(Image& dst, const StaticObject& s, const StaticItemType& type);
    void draw_miniature(Image& dst, const StaticObject& s, const StaticItemType& type);
    void draw_shadow(Image& dst, const StaticObject& s, const StaticItemType& type);

    float sx(double wx) const { return float((wx - cam_x_) * zoom_ + half_w_); }
    float sy(double wy) const { return float((wy - cam_y_) * zoom_ + half_h_); }

    const WorldData& world_;
    TextureCache textures_;
    std::map<int, std::shared_ptr<LoadedSector>> sectors_;
    std::map<int, uint64_t> sector_used_;
    std::map<int, int> liquid_textures_;  // Material * 64 + Bild -> texture.pak-Eintrag (-1 fehlt)
    uint64_t frame_ = 0;
    double cam_x_ = 0, cam_y_ = 0, zoom_ = 1, half_w_ = 0, half_h_ = 0;
    RenderStats stats_;
};

}  // namespace sacred
