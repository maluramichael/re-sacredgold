#pragma once
// The camera of the game and how the equipment window moves it (docs/module-hud.md "The view beside the inventory").
// Numbers are pixels of the picture at zoom 1. Without Windows headers.
#include <cmath>

#include "game/coords.h"

namespace sacred::game {

struct ViewOffset {
    int x = 0, y = 0;
};

// The offset the original gives its view (event 0xD, sent at 0x6B6690, set at 0x6250B0): only a change of the
// equipment window sends one, whoever opens it (inventory, trader, smith, chest). A loaded game starts without.
class WindowViewOffset {
public:
    void update(bool equipment_open) {
        if (equipment_open == open_) return;
        open_ = equipment_open;
        offset_ = open_ ? ViewOffset{100, 40} : ViewOffset{0, -30};
    }
    void reset() { *this = WindowViewOffset(); }
    bool open() const { return open_; }
    ViewOffset offset() const { return offset_; }

private:
    bool open_ = false;
    ViewOffset offset_;
};

// Where the view comes to rest beside the hero's point: the follow halves the way and adds the offset again in every
// frame (0x624FC0), so twice the offset remains.
inline ViewOffset resting_offset(ViewOffset offset) {
    return {2 * offset.x, 2 * offset.y};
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
    void follow(double hero_ux, double hero_uy, double height_units, ViewOffset offset = {}) {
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
        x += offset.x;
        y += offset.y;
    }
};

// The shift of our own camera, which stands on the hero without a glide: the hero comes to rest at the original's
// place beside the windows and back at his usual place when they close. The pace is the original's at 60 frames a
// second, whatever the frame rate.
struct ViewGlide {
    double x = 0, y = 0;

    void reset() { *this = ViewGlide(); }
    void update(double dt, double goal_x, double goal_y) {
        const double rest = std::pow(0.5, dt * 60.0);
        x = goal_x + (x - goal_x) * rest;
        y = goal_y + (y - goal_y) * rest;
    }
};

}  // namespace sacred::game
