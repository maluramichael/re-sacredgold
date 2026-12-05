#pragma once
// Welt über den Renderer (Meilenstein 3/6): dieselben Listen in derselben Reihenfolge wie die
// Software-Darstellung von engine/world (WorldRenderer, docs/module-world.md "Darstellung"), aber als Texturen
// und Dreiecke über engine/gfx/renderer.h (Direct3D 9 oder Software). Dazu bewegliche Objekte (der Held) in
// Liste 3 nach den Statics ihrer Zelle, wie das Original seine Kreaturen einsortiert (OpenSacred
// docs/re/drawing.md "The models": "a model is drawn after every sprite of an earlier row and of an earlier
// cell of its row, and after its cell's statics; the sprites, without the depth test, cover a model drawn
// before them whole").
//
// Ablauf je Bild:
//   1. pump(): fertige Sektoren und Texturen aus dem Hintergrundfaden übernehmen (Hochladen im Hauptfaden,
//      höchstens max_uploads je Bild), Sektoren um die Kamera anfordern, entfernte freigeben.
//   2. Zeilen der Rauten wie WorldRenderer: Boden, Zellketten in fünf Listen, Bodenauflagen, Flüssigkeiten,
//      Listen 0 bis 4. Gezeichnet wird, was das Bild trifft; was nur im Vorlaufrand liegt (prefetch_margin),
//      fordert seine Texturen im Hintergrund an. Fehlt beim Zeichnen ein Sektor oder eine Textur, wird sie
//      sofort geladen (zählt in den Statistiken, sollte beim Laufen selten sein).
// Filter (docs/re/drawing.md "Blending"): Sprites mit Punktfilter und Alphatest > 0x40; Boden, Auflagen,
// Flüssigkeiten und Miniaturen im Original über Zoom 1,2 linear, hier über linear_above (Vorgabe nie).
#include <cstdint>
#include <functional>
#include <vector>

#include "game/game.h"
#include "game/sector_store.h"
#include "gfx/renderer.h"
#include "scene/texture_pages.h"
#include "world/world.h"

namespace sacred::scene {

class Streamer;

// Bewegliches Objekt in der Welt: steht in der Kette der Zelle (cx, cy) und zeichnet sich selbst.
struct SceneObject {
    int cx = 0, cy = 0;
    std::function<void(Renderer&)> draw;
};

struct SceneStats {
    int ground_cells = 0, floor_patches = 0, liquid_cells = 0;
    int sprites = 0, miniatures = 0, shadows = 0, objects = 0;
    int list_counts[5] = {};
    int missing_sprites = 0;
    int cells_walked = 0;
    int sync_sectors = 0;    // Sektoren, die beim Zeichnen fehlten
    int sync_textures = 0;   // Texturen, die beim Zeichnen fehlten
    int prefetches = 0;      // Texturaufträge an den Hintergrund
    int uploads = 0;         // aus dem Hintergrund hochgeladen
    int requested_sectors = 0;
};

class WorldScene {
public:
    WorldScene(Renderer& r, const WorldData& world, game::SectorStore& store, TexturePages& pages,
               Streamer* streamer = nullptr);

    // Zustand eines Gebäudes (Static-Index), Vorgabe 1 (draußen).
    std::function<uint16_t(uint32_t)> building_state;

    bool draw_floors = true, draw_statics = true, draw_shadows = true, draw_liquids = true;
    double prefetch_margin = 0.35;  // Vorlaufrand als Anteil der Bildgröße (0: nur das Bild)
    int max_uploads = 48;           // Texturen aus dem Hintergrund je Bild
    int sector_margin = 1;          // Sektoren um den Zeichenbereich, die im Hintergrund geladen werden
    // Linearer Filter für Boden, Auflagen, Flüssigkeiten und Miniaturen über diesem Zoom. Das Original nimmt 1,2
    // (docs/re/drawing.md "Blending"); vergrößert zeigt das Nähte zwischen den Rauten (Nachbartexel im Blatt),
    // deshalb als Vorgabe nie (Punktfilter, gleich dem Software-Bild), "-linear 1.2" stellt das Original ein.
    double linear_above = 1e9;

    // Übernimmt Ergebnisse des Hintergrundfadens und fordert Sektoren für die Ansicht an.
    void pump(const game::View& v);
    // Zeichnet die Welt (Renderer muss in begin_frame/end_frame stehen). time_s treibt die Flüssigkeiten.
    void render(const game::View& v, double time_s, const std::vector<SceneObject>& objects);

    const SceneStats& stats() const { return stats_; }

private:
    struct CellRef {
        int cx, cy;
        const game::SectorData* sector;
        const Cell* cell;
    };
    struct Entry {
        const StaticObject* object;
        const StaticItemType* type;
        uint8_t kind;  // 1 Sprite, 2 Miniatur, 8 Schatten, 0x11 Sprite mit Schatten davor, 0x40 Objekt
        int object_index;
    };
    struct Range {
        int d_lo, d_hi, k_lo, k_hi;          // Zeilen d = cx + cy, Spalten k = cx - cy
        int gd0, gd1, gk0, gk1;              // Boden
        int od0, od1, ok0, ok1;              // Statics
    };

    Range range_for(const game::View& v, double margin_px_x, double margin_px_y) const;
    const Cell* cell_at(int cx, int cy, const game::SectorData** owner);
    bool building_admits(const CellRef& ref, const StaticObject& s, const StaticItemType& type);
    const TexRef* tex_draw(uint32_t index);
    void tex_prefetch(uint32_t index);
    // Lage eines Vierecks gegen Bild und Vorlauf: 2 zeichnen, 1 nur vorladen, 0 nichts.
    int classify(const float* xs, const float* ys, int n) const;
    void set_filter(TextureFilter f);
    void set_alpha(bool on);

    void draw_ground(const CellRef& ref);
    void draw_floor(const CellRef& ref, const FloorPatch& f);
    void draw_liquid(const CellRef& ref, double time_s);
    void draw_entry(const Entry& e, const std::vector<SceneObject>& objects);
    void draw_sprite(const StaticObject& s, const StaticItemType& type);
    void draw_miniature(const StaticObject& s, const StaticItemType& type);
    void draw_shadow(const StaticObject& s, const StaticItemType& type);

    float sx(double wx) const { return float((wx - cam_x_) * zoom_ + half_w_); }
    float sy(double wy) const { return float((wy - cam_y_) * zoom_ + half_h_); }

    Renderer& r_;
    const WorldData& world_;
    game::SectorStore& store_;
    TexturePages& pages_;
    Streamer* streamer_;
    std::vector<int> liquid_textures_;  // Material * 64 + Bild -> texture.pak-Eintrag, -2 unbekannt, -1 fehlt
    double cam_x_ = 0, cam_y_ = 0, zoom_ = 1, half_w_ = 0, half_h_ = 0;
    float view_w_ = 0, view_h_ = 0, pre_x_ = 0, pre_y_ = 0;
    TextureFilter filter_ = TextureFilter::Point;
    TextureFilter world_filter_ = TextureFilter::Point;
    bool alpha_ = false;
    int last_sector_id_ = -1;
    const game::SectorData* last_sector_ = nullptr;
    SceneStats stats_;
};

}  // namespace sacred::scene
