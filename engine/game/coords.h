#pragma once
// Koordinaten des Spiels (Meilenstein 6): Welteinheiten, Zellen, Weltpixel der Schrägansicht und der Rahmen
// der Modelle. Ohne Windows-Header.
//
// Welteinheiten (OpenSacred docs/re/movement.md "Positions and layers", docs/re/drawing.md "The models' turn"):
//   eine Zelle hat die Seite 53,66563 Einheiten (0x892044, = sqrt(48^2 + 24^2)); Zelle = Einheiten / 53,66563,
//   abgeschnitten (0x6224E0). Laufgeschwindigkeiten sind Einheiten je Sekunde (docs/re/movement.md "The speed").
// Weltpixel wie engine/world (docs/module-world.md "Darstellung" und "Lage der Rauten"):
//   für einen Punkt im Raster g = Einheiten / 53,66563 (die Zelle (cx, cy) deckt [cx, cx + 1) x [cy, cy + 1)) gilt
//   X = 48 (gx - gy), Y = 24 (gx + gy), ohne Verschiebung. Die Matrix ist die des Originals (0x622580, 0x6225B0:
//   Rasterachse x nach (48, 24) / 53,66563, y nach (-48, 24) / 53,66563), in derselben Ebene liegen die Statics.
//   Die Mitte der Zelle liegt damit bei Y = 24 (cx + cy) + 24 (engine/world cell_world_y), am Orakel belegt: Held
//   und Truhe der Kapelle stehen im Original 24 Zeilen tiefer als bei der früheren Verschiebung um -24.
// Rahmen der Modelle (docs/re/drawing.md "Depth"): orthografisch ortho(+-267, +-200, -600, 2500) für 1024 x 768,
//   also 768 / 400 = 1,92 Pixel je Modelleinheit bei Zoom 1; die Kamera schaut unter atan(1/2) herab (von
//   1.200 Einheiten zurück und 600 hoch). Modellrahmen: x nach rechts auf dem Bildschirm, y zum Betrachter (auf
//   dem Boden), z nach oben. Eine Modelleinheit nach oben sind 1,92 * cos(atan 1/2) = 1,717 Pixel ("1.72" in
//   drawing.md), eine zum Betrachter 1,92 * sin(atan 1/2) = 0,859 Pixel nach unten.
#include <climits>
#include <cmath>

namespace sacred::game {

constexpr double kCellUnits = 53.66563;           // Seite einer Zelle in Welteinheiten (0x892044)
constexpr double kModelPixels = 768.0 / 400.0;    // Pixel je Modelleinheit bei Zoom 1
constexpr double kViewSin = 0.44721359549995793;  // sin(atan 1/2) = 1 / sqrt(5)
constexpr double kViewCos = 0.89442719099991586;  // cos(atan 1/2) = 2 / sqrt(5)
constexpr int kWorldCells = 6400;                 // 100 x 64 Zellen je Achse
// Ein Kreis vom Halbmesser R Welteinheiten wird zur Ellipse mit den Halbachsen 1,265 R und 0,632 R Pixeln (48 und 24
// je Zelle mal sqrt 2); im Modellrahmen (1,92 Pixel je Einheit waagerecht, 0,859 zum Betrachter) sind das diese
// Halbmesser je Welteinheit.
constexpr double kWorldToModelX = 1.41421356237 * 48.0 / 53.66563 / (768.0 / 400.0);
constexpr double kWorldToModelY = 1.41421356237 * 24.0 / 53.66563 / (768.0 / 400.0 * 0.44721359549995793);

struct CellPos {
    int x = 0, y = 0;
    int floor = 0;  // 0 Boden, n Stockwerk n des Gebäudes dort (Positions-Byte +0x0C, docs/re/movement.md)
    bool operator==(const CellPos& o) const { return x == o.x && y == o.y && floor == o.floor; }
    bool operator!=(const CellPos& o) const { return !(*this == o); }
};

// Tempo in Welteinheiten je Sekunde (0x4F75F0): Satz aus Creature.pak * GameSpeed * f, abgeschnitten; f ist das
// Schrittmaß (Takt) mal 0,01 in einfacher Genauigkeit (0x890CB0), deshalb 296 statt 297 für die Seraphim.
inline int move_speed(int record_speed, double game_speed, int pace) {
    const float f = float(double(pace) * double(0.01f));
    return int(double(record_speed) * double(float(game_speed)) * double(f));
}

// Length of (dx, dy). std::hypot of the XP toolset costs a quarter of a busy frame when every creature asks.
inline double flat_length(double dx, double dy) {
    return std::sqrt(dx * dx + dy * dy);
}
// The same as int(std::floor(u / kCellUnits)), without the call into the CRT that std::floor is with the XP toolset:
// the autopilot asks for the cell of every creature in every frame, and the call was a tenth of its time.
inline int unit_to_cell(double u) {
    const double cells = u / kCellUnits;
    const int toward_zero = int(cells);
    // Between INT_MIN - 1 and INT_MIN the truncation is INT_MIN and one less would overflow: stay there. Beyond that
    // int(cells) is undefined, as int(std::floor(cells)) was; the world is far smaller.
    return double(toward_zero) > cells && toward_zero != INT_MIN ? toward_zero - 1 : toward_zero;
}
inline double cell_center_units(int c) {
    return (double(c) + 0.5) * kCellUnits;
}

// Welteinheiten -> Weltpixel (Höhe 0).
inline double units_to_px_x(double ux, double uy) {
    return 48.0 * (ux - uy) / kCellUnits;
}
inline double units_to_px_y(double ux, double uy) {
    return 24.0 * (ux + uy) / kCellUnits;
}
// Weltpixel (Höhe 0) -> Welteinheiten.
inline void px_to_units(double X, double Y, double& ux, double& uy) {
    const double a = X / 48.0, b = Y / 24.0;  // gx - gy, gx + gy
    ux = (a + b) * 0.5 * kCellUnits;
    uy = (b - a) * 0.5 * kCellUnits;
}

// Kamera des Originals. Ziel (aus dem Speicher des Orakels, docs/module-world.md "Kamera"): der Punkt des Helden in
// Weltpixeln samt Standhöhe, auf ganze Pixel abgeschnitten. Die Lage in Welteinheiten ist im Original ganzzahlig
// (Objekt +0x1C, +0x20; Start der Seraphim 173688, 134781). Folge (0x610380, OpenSacred docs/re/drawing.md "The view's
// point"): je Bild den halben Weg, jede Hälfte zur Null hin abgeschnitten, deshalb bleibt nach einem Gang ein Pixel
// Abstand; über 256 Pixel auf einer Achse und beim ersten Setzen sofort aufs Ziel.
struct OriginalCamera {
    bool placed = false;
    int x = 0, y = 0;

    void reset() { placed = false; }
    void follow(double hero_ux, double hero_uy, double height_units) {
        const double ux = std::floor(hero_ux), uy = std::floor(hero_uy);
        const int gx = int(std::floor(units_to_px_x(ux, uy)));
        const int gy = int(std::floor(units_to_px_y(ux, uy) - height_units * kModelPixels * kViewCos));
        const int hx = (gx - x) / 2, hy = (gy - y) / 2;  // C++ schneidet zur Null hin ab
        if (!placed || hx > 256 || hx < -256 || hy > 256 || hy < -256) {
            x = gx;
            y = gy;
            placed = true;
        } else {
            x += hx;
            y += hy;
        }
    }
};

// Richtung im Raster (Welteinheiten) -> Richtung im Modellrahmen (x rechts, y zum Betrachter), normiert.
// OpenSacred docs/re/drawing.md "The models' turn" (0x44DBF0): Punkt und Punkt plus Richtung auf den
// Bildschirm, zurück durch den Blick der Modelle, Unterschied normiert.
inline void grid_dir_to_model(double dx, double dy, double& a, double& b) {
    const double sx = 48.0 * (dx - dy) / kCellUnits, sy = 24.0 * (dx + dy) / kCellUnits;
    a = sx / kModelPixels;
    b = sy / (kModelPixels * kViewSin);
    const double l = std::sqrt(a * a + b * b);
    if (l > 1e-9) {
        a /= l;
        b /= l;
    } else {
        a = 1;
        b = 0;
    }
}

// Offset of a point of a model (x ahead, y to its left as in SceneModel::draw) that faces (a, b) in the model frame
// -> world units on the ground; its height does not count.
struct GroundOffset {
    double x = 0, y = 0;
};
inline GroundOffset model_offset_to_units(double a, double b, double x, double y) {
    GroundOffset o;
    px_to_units((a * x + b * y) * kModelPixels, (b * x - a * y) * kModelPixels * kViewSin, o.x, o.y);
    return o;
}

}  // namespace sacred::game
