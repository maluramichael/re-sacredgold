#pragma once
// Spielzustand ohne Fenster (Meilenstein 6): der Held mit Lage, Ebene, Richtung, Weg und Gangart, die Zustände
// der Gebäude, Laufen entlang eines Wegs. Ohne Windows-Header, ohne Renderer.
//
// Herkunft (OpenSacred docs/re/movement.md, dort "confirmed by code"):
//   - Weg: Punkte des Wegs sind die Zellmitten ab dem Nachbarn des Starts, die Zielzelle ihr genauer Punkt
//     ("The way's points"); ein gerader Weg hat nur den Zielpunkt.
//   - Laufen (0x5941A0): je Bild Strecke = Tempo * Bildzeit (auf 0,3 s begrenzt) entlang der Abschnitte; eine Zelle,
//     die den Schritt abweist, lässt den Helden stehen, die Stelle auf dem Weg läuft weiter.
//   - Tempo (0x4F75F0): Creature.pak Gehen (+0x26) oder Laufen (+0x28) * GameSpeed * Takt / 100, abgeschnitten;
//     Seraphim 296 und 115 Einheiten je Sekunde, so auch im Speicher des Originals.
//   - Erneute Suche im Welttakt von 0,1 s (0x4F4770, nur mit der Wegsuche der Exe): nach 0,5 s, nach dem ersten Punkt
//     eines gesuchten Wegs, am Ende eines abgeschnittenen.
//   - Angekommen läuft die Gangbewegung noch 0,1 s am Ort (zweiter Takt), dann blendet das Stehen über 0,15 s ein
//     (0x4F7192); Gehen und Laufen blenden über 0,125 s / (Takt / 100) ein (0x4F5537, 0x593320).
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
    double run_speed = 296.0;   // Welteinheiten je Sekunde
    double walk_speed = 115.0;  // mit Umschalt (Gangart 1 der Exe)
    double clip_rate = 1.65;    // Bewegungen beim Gehen und Laufen: GameSpeed * Takt / 100
    double stand_rate = 1.25;   // im Stehen: GameSpeed (0x4F7192 spielt das Stehen mit dem Faktor 1)
    bool exe_path_search =
        false;  // Original-Modus: Wegsuche der Exe (0x4F8AF0) statt A*, path.h PathOptions::exe_search
};

enum class Gait : uint8_t { Stand = 0, Walk = 1, Run = 2 };

struct WayPoint {
    double x = 0, y = 0;  // Welteinheiten
};

// Wegpunkte eines Suchergebnisses wie 0x4F7710: die gerade Linie nur das Ziel, sonst die Zellen ab dem Nachbarn des
// Starts (mit exe als ganze Einheiten, ein Punkt vor einem Schrägschritt um 14 in dessen Richtung, Tabelle 0x9556E0;
// höchstens 12, dann ist cut gesetzt). (gx, gy) ist der Zielpunkt; er steht für die Zielzelle. floors bekommt die
// Ebene je Punkt, wenn nicht null.
void way_points(const Path& p, const CellPos& start, double gx, double gy, bool exe, std::vector<WayPoint>& way,
                std::vector<int>* floors, bool& cut, bool limit = true);
// Ist der Zielpunkt selbst erreicht (kein Teilziel, kein Teilweg)?
bool way_reaches(const Path& p, double gx, double gy);

struct Hero {
    double x = 0, y = 0;  // Welteinheiten
    double lift = 0;      // above the ground in a jump (0x44DFE0), only shown
    int floor = 0;
    bool on_stairs = false;
    double dir_x = 1, dir_y = 1;  // Richtung im Raster (Welteinheiten), Vorgabe nach rechts unten
    Gait gait = Gait::Stand;
    std::vector<WayPoint> way;
    size_t next = 0;
    double clip_time = 0;   // Zeit in der laufenden Bewegung (schon mit clip_rate bzw. stand_rate)
    double distance = 0;    // gelaufene Strecke insgesamt (Messung)
    uint32_t building = 0;  // Gebäude (Static-Index) der Ebene > 0, sonst 0
    // Der Gang wie 0x5941A0 und 0x4F4770 (gespeichert im Abschnitt WALK):
    double walk_x = 0, walk_y = 0;      // Stelle auf dem Weg; läuft weiter, wenn die Zelle den Helden abweist
    double carry = 0;                   // less than a unit, left over at a way point (+0x379); not saved
    double target_x = 0, target_y = 0;  // Ziel des Befehls, für die erneute Suche
    int target_floor = -1;
    double search_x = 0, search_y = 0;  // von wo zuletzt gesucht wurde
    double search_age = 0, tick = 0;    // seit der letzten Suche; Rest des Welttakts von 0,1 s
    bool searched = false;              // gesuchter Weg: er wird ohne gerade Linie wieder gesucht
    bool cut = false;                   // Weg bei 12 Punkten abgeschnitten
    bool direct = false;                // gehaltene Taste: gerade auf den Zeiger zu (0x4FB7E0)
    double run_on = 0;                  // angekommen: die Gangbewegung läuft noch so lange weiter
    // Gezeigte Bewegung und die Überblendung von der vorigen (nur Anzeige, nicht gespeichert).
    Gait anim = Gait::Stand;
    Gait moved = Gait::Run;  // letzte Gangart
    Gait fade = Gait::Stand;
    double fade_time = 0, fade_left = 0, fade_len = 0;
    // Gewicht der gezeigten Bewegung gegen die vorige, 1 ohne Überblendung.
    double blend_weight() const { return fade_left > 0 && fade_len > 0 ? 1.0 - fade_left / fade_len : 1.0; }
    int cell_x() const { return unit_to_cell(x); }
    int cell_y() const { return unit_to_cell(y); }
    CellPos cell() const { return CellPos{cell_x(), cell_y(), floor}; }
};

class Game {
public:
    Game(Terrain& terrain, const HeroConfig& cfg) : terrain_(terrain), cfg_(cfg) {}

    Terrain& terrain() { return terrain_; }
    const HeroConfig& config() const { return cfg_; }
    // Tempo und Takt der Bewegung ändern (im Sattel gelten die des Pferdes, game/horses.h).
    void set_speeds(double run, double walk, double clip_rate) {
        cfg_.run_speed = run;
        cfg_.walk_speed = walk;
        cfg_.clip_rate = clip_rate;
    }
    // Im Sattel: das Pferd betritt weder Teleporte noch Treppen noch Eingänge (Terrain::mount_blocked).
    void set_mounted(bool on) { mounted_ = on; }
    // Art 1094 of the Daemon: she crosses water and chasms (Terrain::passable) until HeroArts ends the flight.
    void set_flying(bool on) { flying_ = on; }
    bool flying() const { return flying_; }
    const Hero& hero() const { return hero_; }

    // Held an die Mitte der Zelle setzen (Ebene aus der Startposition), Gebäudezustand wie beim Betreten.
    void place_hero(const CellPos& c);
    // Laufen oder Gehen zum Punkt (Welteinheiten) auf Ebene floor (< 0: egal). false, wenn kein Weg (der Held bleibt).
    bool walk_to(double ux, double uy, int floor, Gait gait = Gait::Run);
    bool walk_to_cell(const CellPos& c, Gait gait = Gait::Run) {
        return walk_to(cell_center_units(c.x), cell_center_units(c.y), c.floor, gait);
    }
    // Gehaltene Maustaste (0x60F130 nach 0,4 s, 0x4FB7E0): gerade auf den Punkt unter dem Zeiger zu, je Takt neu,
    // höchstens eine Sekunde weit, um eine geschlossene Zelle auf eine daneben. release beendet den Gang.
    void steer(double ux, double uy, Gait gait = Gait::Run);
    void release();
    void stop();
    // The way under way is walked facing back (0x4FD0F0, step back from a target too close); any new order ends it.
    void walk_backwards(bool on) { backwards_ = on; }
    // Den Helden während eines Sprungs einer Kampfkunst versetzen (ohne Auslöser, wie 0x44DED0).
    void move_hero(double ux, double uy) {
        hero_.x = ux;
        hero_.y = uy;
    }
    void lift_hero(double z) { hero_.lift = z; }
    // Blickrichtung im Raster setzen (Kampf: der Held wendet sich seinem Ziel zu, docs/module-combat.md).
    void face(double dx, double dy);
    // The walkable cells of the nearest ring around the hero that has any, at most rings away (0x5880CB); empty: none.
    std::vector<CellPos> nearest_ground(int rings);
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
        hero_.anim = hero_.gait;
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
    bool find_way(double ux, double uy, int floor, bool straight);
    void start(Gait gait);
    void arrive();
    bool may_enter(int cx, int cy) const;
    void advance(double dt);
    void animate(double dt);

    Terrain& terrain_;
    HeroConfig cfg_;
    Hero hero_;
    bool mounted_ = false;
    bool flying_ = false;
    bool backwards_ = false;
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

// Zielpunkt eines Klicks, der die Zelle cell gefunden hat (0x616AD0): liegt der Punkt unter dem Zeiger auf Höhe 0
// in dieser Zelle und ist sie auf dem Boden, gilt er selbst, sonst die Mitte der Zelle; ganze Welteinheiten.
void click_point(const View& v, double sx, double sy, const CellPos& cell, double& ux, double& uy);

// Zelle unter einem Bildpunkt (OpenSacred docs/re/movement.md "The cursor's point", 0x616AD0): ab der Zelle
// des Weltpunkts auf Höhe 0 die Rauten auf ihrer Standhöhe absuchen (Schritte (+1, +1) nach unten und
// zwölf zurück, je Schritt die Zellen (0, 0), (1, 0), (0, 1)), Masse und Mauern (Halbbyte 1, 2) und nicht
// begehbare Zellen auslassen, von mehreren die vorderste (größtes cx + cy). Stockwerke zählen auf der Ebene des
// Helden und Stockwerk 1 vom Boden aus. false, wenn keine Zelle passt.
bool screen_to_cell(Terrain& t, const View& v, double sx, double sy, int hero_floor, CellPos& out);
// Ziel der gehaltenen Taste (0x4FB8AF): aus dem Abstand (sx, sy) des Zeigers vom Helden in Bildpunkten, in
// Welteinheiten (sx + sy, sy - sx / 2) vom Helden aus. Das ist nicht der Boden unter dem Zeiger.
inline WayPoint held_point(const Hero& h, double sx, double sy) {
    return WayPoint{h.x + sx + sy, h.y + sy - sx / 2};
}
// Bildpunkt der Mitte der Zelle auf ihrer Standhöhe auf Ebene floor.
void cell_to_screen(Terrain& t, const View& v, int cx, int cy, int floor, double& sx, double& sy);

}  // namespace sacred::game
