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
// Bäume vor Figuren (0x62FF60, Typflag 0x10, docs/module-world.md "Durchsichtige Bäume"): jede Ecke eines Stücks im
// Kasten TransSize um den Punkt einer vorher gezeichneten Figur bekommt Alpha TransValu * (1 - k) +
// (255 - TransValu) * min(d / TransSize, 1); k wächst nach jedem Sprite um getroffene Ecken / (4 * Stücke) bis 0,8.
#include <cstdint>
#include <functional>
#include <vector>

#include "game/game.h"
#include "game/sector_store.h"
#include "gfx/renderer.h"
#include "scene/lighting.h"
#include "scene/texture_pages.h"
#include "world/world.h"

namespace sacred::scene {

class Streamer;

// Bewegliches Objekt in der Welt: steht in der Kette der Zelle (cx, cy) und zeichnet sich selbst.
struct SceneObject {
    int cx = 0, cy = 0;
    std::function<void(Renderer&)> draw;
    // Danach gezeichnete Bäume werden um diesen Bildschirmpunkt durchsichtig (Mitte der Figur, Held und Kämpfende).
    bool fades = false;
    float fade_x = 0, fade_y = 0;
};

// Alpha einer Baumecke im Abstand distance (Bildpixel) von einem Punkt (0x630761 bis 0x6307AE): reach = TransSize
// mal Zoom, at_point = TransValu, k der bisher aufgelaufene Anteil (0 bis 0,8). Abgeschnitten wie _ftol.
uint32_t tree_fade_alpha(float distance, float reach, float at_point, float k);

struct SceneStats {
    int ground_cells = 0, floor_patches = 0, liquid_cells = 0;
    int sprites = 0, miniatures = 0, shadows = 0, objects = 0;
    int faded_corners = 0;  // durchsichtig gemachte Ecken von Baumstücken
    int list_counts[5] = {};
    int missing_sprites = 0;
    int cells_walked = 0;
    int sync_sectors = 0;   // Sektoren, die beim Zeichnen fehlten
    int sync_textures = 0;  // Texturen, die beim Zeichnen fehlten
    int prefetches = 0;     // Texturaufträge an den Hintergrund
    int uploads = 0;        // aus dem Hintergrund hochgeladen
    int requested_sectors = 0;
};

class WorldScene {
public:
    WorldScene(Renderer& r, const WorldData& world, game::SectorStore& store, TexturePages& pages,
               Streamer* streamer = nullptr);

    // Zustand eines Gebäudes (Static-Index), Vorgabe 1 (draußen).
    std::function<uint16_t(uint32_t)> building_state;

    bool draw_floors = true, draw_statics = true, draw_shadows = true, draw_liquids = true;
    bool fade_trees = true;
    // Balance.bin TransSize und TransValu (BalanceTable::kTransSize, kTransValu): Reichweite in Pixeln bei Zoom 1
    // und Alpha am Punkt.
    float fade_radius = 190, fade_alpha = 50;
    double prefetch_margin = 0.35;  // Vorlaufrand als Anteil der Bildgröße (0: nur das Bild)
    int max_uploads = 48;           // Texturen aus dem Hintergrund je Bild
    int sector_margin = 1;          // Sektoren um den Zeichenbereich, die im Hintergrund geladen werden
    // Linearer Filter für Boden, Auflagen, Flüssigkeiten und Miniaturen über diesem Zoom. Das Original nimmt 1,2
    // (docs/re/drawing.md "Blending"); vergrößert zeigt das Nähte zwischen den Rauten (Nachbartexel im Blatt),
    // deshalb als Vorgabe nie (Punktfilter, gleich dem Software-Bild), "-linear 1.2" stellt das Original ein.
    double linear_above = 1e9;

    // From now on pump() loads the sectors of the view itself instead of asking the thread. Creatures only think and
    // fight in loaded sectors, so the frame in which the thread delivers one would change the course of the game
    // (autopilot).
    void load_sectors_at_once() { sectors_at_once_ = true; }
    // Übernimmt Ergebnisse des Hintergrundfadens und fordert Sektoren für die Ansicht an.
    void pump(const game::View& v);
    // Zeichnet die Welt (Renderer muss in begin_frame/end_frame stehen). time_s treibt die Flüssigkeiten.
    void render(const game::View& v, double time_s, const std::vector<SceneObject>& objects);

    const SceneStats& stats() const { return stats_; }
    // Lichtquellen der Statics der letzten render() (Typflag 0x20000, Radius über 10, wie 0x41B170).
    const std::vector<LightSource>& lights() const { return lights_; }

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
        int d_lo, d_hi, k_lo, k_hi;  // Zeilen d = cx + cy, Spalten k = cx - cy
        int gd0, gd1, gk0, gk1;      // Boden
        int od0, od1, ok0, ok1;      // Statics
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
    // Alpha der Ecke eines Baumstücks nach allen Punkten (der letzte Treffer gilt, jeder zählt mit).
    uint32_t faded_color(float x, float y);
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
    bool sectors_at_once_ = false;
    const game::SectorData* last_sector_ = nullptr;
    SceneStats stats_;
    std::vector<LightSource> lights_;
    struct FadePoint {
        int x, y;
        uint32_t corners;  // bisher getroffene Ecken
        float k;
    };
    std::vector<FadePoint> fade_points_;  // höchstens 99 je Bild (0x631665)
};

}  // namespace sacred::scene
