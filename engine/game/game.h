#pragma once
// Spielzustand ohne Fenster (Meilenstein 6): der Held mit Lage, Ebene, Richtung, Weg und Gangart, die Zustände
// der Gebäude, Laufen entlang eines Wegs. Ohne Windows-Header, ohne Renderer.
//
// Herkunft (OpenSacred docs/re/movement.md, dort "confirmed by code"):
//   - Weg: Punkte des Wegs sind die Zellmitten ab dem Nachbarn des Starts, die Zielzelle ihr genauer Punkt
//     ("The way's points"); ein gerader Weg hat nur den Zielpunkt.
//   - Laufen (0x5941A0): je Bild Strecke = Tempo * Bildzeit (auf 0,3 s begrenzt) entlang der Abschnitte.
//   - Tempo (0x4F75F0, "The speed"): Creature.pak Laufen (+0x28) * GameSpeed (Balance.bin, 1,25) * Takt / 100;
//     Takt 130 für jede Kreatur außer Pferden und Waldelfe, plus Itemwirkung 812. Im Original gemessen: die
//     Seraphim läuft 294 Einheiten je Sekunde (Formel 180 * 1,25 * 1,32 = 297). Die Bewegung spielt mit
//     GameSpeed * Takt / 100.
//   - Ebenen und Gebäudezustände ("Changing layers"): Eingang setzt den Zustand 2, Ausgang 1, ein Schritt auf
//     Stockwerk n 1 << n; im Gebäudezustand sind die Masken der Statics gewählt (docs/re/drawing.md
//     "Buildings: masks and layers").
//   - Richtung: der Läufer schaut in Richtung seines Schritts im Raster (0x44DD90 aus 0x5941A0).
#include <cstdint>
#include <map>
#include <vector>

#include "game/coords.h"
#include "game/path.h"

namespace sacred::game {

class Terrain;

struct HeroConfig {
    double run_speed = 297.0;  // Welteinheiten je Sekunde
    double clip_rate = 1.65;   // GameSpeed * Takt / 100
    bool exe_path_search =
        false;  // Original-Modus: Wegsuche der Exe (0x4F8AF0) statt A*, path.h PathOptions::exe_search
};

enum class Gait : uint8_t { Stand = 0, Run = 2 };

struct WayPoint {
    double x = 0, y = 0;  // Welteinheiten
};

struct Hero {
    double x = 0, y = 0;  // Welteinheiten
    int floor = 0;
    bool on_stairs = false;
    double dir_x = 1, dir_y = 1;  // Richtung im Raster (Welteinheiten), Vorgabe nach rechts unten
    Gait gait = Gait::Stand;
    std::vector<WayPoint> way;
    size_t next = 0;
    double clip_time = 0;   // Zeit in der laufenden Bewegung (schon mit clip_rate)
    double distance = 0;    // gelaufene Strecke insgesamt (Messung)
    uint32_t building = 0;  // Gebäude (Static-Index) der Ebene > 0, sonst 0
    int cell_x() const { return unit_to_cell(x); }
    int cell_y() const { return unit_to_cell(y); }
    CellPos cell() const { return CellPos{cell_x(), cell_y(), floor}; }
};

class Game {
public:
    Game(Terrain& terrain, const HeroConfig& cfg) : terrain_(terrain), cfg_(cfg) {}

    Terrain& terrain() { return terrain_; }
    const HeroConfig& config() const { return cfg_; }
    const Hero& hero() const { return hero_; }

    // Held an die Mitte der Zelle setzen (Ebene aus der Startposition), Gebäudezustand wie beim Betreten.
    void place_hero(const CellPos& c);
    // Laufen zum Punkt (Welteinheiten) auf Ebene floor (< 0: egal). false, wenn kein Weg (der Held bleibt).
    bool walk_to(double ux, double uy, int floor);
    bool walk_to_cell(const CellPos& c) { return walk_to(cell_center_units(c.x), cell_center_units(c.y), c.floor); }
    void stop();
    // Blickrichtung im Raster setzen (Kampf: der Held wendet sich seinem Ziel zu, docs/module-combat.md).
    void face(double dx, double dy);
    void update(double dt);

    const Path& last_path() const { return last_path_; }
    // Zustand des Gebäudes (Static-Index), Vorgabe 1 (draußen, Triggers.PAK hat überall 1).
    uint16_t building_state(uint32_t building) const;
    const std::map<uint32_t, uint16_t>& building_states() const { return states_; }
    // Erweiterung Paket interact: Gebäudezustand aus SetTriggerState mit Zelle (OpenSacred docs/re/netscript.md
    // "Order traps": das Wort ersetzt den Zustand wie die Schritte des Helden).
    void set_building_state(uint32_t building, uint16_t state) { states_[building] = state; }

    // Spielstand laden (savegame.h): der Held (an Ort und Stelle überschrieben, Zeiger darauf bleiben gültig) und alle
    // Gebäudezustände; Weg der letzten Suche und betretene Zellen werden geleert.
    void restore(const Hero& hero, std::map<uint32_t, uint16_t> states) {
        hero_ = hero;
        states_ = std::move(states);
        last_path_ = Path();
        entered_cells_.clear();
    }

    // Standhöhe des Helden in Modelleinheiten (zweite Eckhöhen * 2,5 plus Stockwerkshöhe).
    double hero_height();

    // Erweiterung Paket interact: Zellen, die der Held seit dem letzten Abholen beim Laufen betreten hat (mit der
    // Ebene nach dem Betreten), für die Auslöseflächen der Skripte. place_hero (Teleport) trägt nichts ein: ein
    // Teleport löst keinen Auslöser aus (OpenSacred docs/re/netscript.md "Base triggers", im Original gesehen).
    std::vector<CellPos> take_entered_cells() {
        std::vector<CellPos> r;
        r.swap(entered_cells_);
        return r;
    }

private:
    void entered(const CellPos& prev);

    Terrain& terrain_;
    HeroConfig cfg_;
    Hero hero_;
    Path last_path_;
    std::map<uint32_t, uint16_t> states_;
    std::vector<CellPos> entered_cells_;
};

// Kamera der Schrägansicht: Weltpixel in der Bildmitte, Zoom (1 = ein Texel je Pixel wie das Original bei 1),
// Bildgröße. Größere Bilder zeigen mehr Welt.
struct View {
    double cam_x = 0, cam_y = 0;
    double zoom = 1;
    int width = 1280, height = 720;

    double screen_x(double wx) const { return (wx - cam_x) * zoom + width * 0.5; }
    double screen_y(double wy) const { return (wy - cam_y) * zoom + height * 0.5; }
    double world_x(double sx) const { return (sx - width * 0.5) / zoom + cam_x; }
    double world_y(double sy) const { return (sy - height * 0.5) / zoom + cam_y; }
    void center_on_units(double ux, double uy) {
        cam_x = units_to_px_x(ux, uy);
        cam_y = units_to_px_y(ux, uy);
    }
};

// Zoom für eine Bildhöhe, wenn nichts eingestellt ist: ganzzahlig, damit der Punktfilter scharf bleibt, und so,
// dass mindestens 1.000 Bildzeilen Welt zu sehen sind (1080p: 1, 1440p: 1, 2160p: 2). Eigene Festlegung
// (docs/module-gfx.md "Auflösungsmodus").
double default_zoom(int height);

// Zelle unter einem Bildpunkt (OpenSacred docs/re/movement.md "The cursor's point", 0x616AD0): ab der Zelle
// des Weltpunkts auf Höhe 0 die Rauten mit ihrer gezeichneten Höhe absuchen (Schritte (+1, +1) nach unten und
// zwei zurück, je Schritt die Zellen (0, 0), (1, 0), (0, 1)), Masse und Mauern (Halbbyte 1, 2) und nicht
// begehbare Zellen auslassen, von mehreren die vorderste (größtes cx + cy). Stockwerke zählen auf der Ebene des
// Helden und Stockwerk 1 vom Boden aus. false, wenn keine Zelle passt.
bool screen_to_cell(Terrain& t, const View& v, double sx, double sy, int hero_floor, CellPos& out);
// Bildpunkt der Mitte der Zelle mit ihrer gezeichneten Höhe.
void cell_to_screen(Terrain& t, const View& v, int cx, int cy, double& sx, double& sy);

}  // namespace sacred::game
