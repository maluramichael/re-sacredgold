#pragma once
// Kartendaten der Welt (docs/module-hud.md "Karten"): Abbildung auf die Weltkarte und auf die Übersichtskarte, Namen
// ihrer Bilder in texture.pak und die Orte, die die Weltkarte fest eingebaut hat. Positionen in Welteinheiten
// (53,66563 je Zelle, 0x891DD8). Reine Rechnung ohne Fenster.
#include <cstddef>
#include <cstdio>
#include <string>

namespace sacred::mapdata {

constexpr double kUnits = 53.66563;  // Welteinheiten je Zelle

// Weltkarte: 8 x 11 Bilder zu 256 (Zeilen 0 bis 2 Unterwelt, 3 bis 10 Ancaria).
constexpr int kWorldCols = 8, kWorldRows = 11, kTile = 256;
constexpr int kWorldWidth = kWorldCols * kTile, kWorldHeight = kWorldRows * kTile;

// Weltkarte (0x6CB3B0): Schrägebene (0x622620: (x - y) * 48 / 53,66563, (x + y) * 24 / 53,66563) mal 0,007446 bzw.
// 0,014914 plus (1018,74994, -186,94739), die Werte bei 0x8966B8 bis 0x8966C4.
constexpr double kWorldScaleX = 0.007446, kWorldScaleY = 0.014914, kWorldOffX = 1018.74994, kWorldOffY = -186.94739;

inline void world_map_pixel(double ux, double uy, double& mx, double& my) {
    mx = (ux - uy) * 48.0 / kUnits * kWorldScaleX + kWorldOffX;
    my = (ux + uy) * 24.0 / kUnits * kWorldScaleY + kWorldOffY;
}

inline void world_map_units(double mx, double my, double& ux, double& uy) {
    const double d = (mx - kWorldOffX) / (48.0 / kUnits * kWorldScaleX);  // x - y
    const double s = (my - kWorldOffY) / (24.0 / kUnits * kWorldScaleY);  // x + y
    ux = (s + d) * 0.5;
    uy = (s - d) * 0.5;
}

// Übersichtskarte und Lupe: ein Zwölftel der Schrägebene, also je Zelle (4, 2) Pixel.
inline void lens_pixel(double ux, double uy, double& lx, double& ly) {
    lx = (ux - uy) / kUnits * 4.0;
    ly = (ux + uy) / kUnits * 2.0;
}

// Linke obere Ecke des Bildes MINIMAP<x><y> (256 x 256) in Pixeln der Übersichtskarte. Die Raute des Sektors (512 x
// 256) hat ihre obere Ecke bei (links + 256, oben).
inline void sector_picture_corner(int sx, int sy, double& lx, double& ly) {
    lx = (sx - sy) * 256.0 - 256.0;
    ly = (sx + sy) * 128.0;
}

inline std::string minimap_name(int sx, int sy) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "MINIMAP%03d%03d.TGA", sx, sy);
    return buf;
}

inline std::string world_tile_name(int row, int col) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), row < 3 ? "UI_WORLDMAPUW%d%d.TGA" : "UI_WORLDMAPX%d%d.TGA", row < 3 ? row : row - 3,
                  col);
    return buf;
}

// Zeichen der Teleporter auf der Weltkarte: die Zellen der Fälle 0 bis 12 der Sprungtabelle 0x6C92C0 (selbst gelesen).
// Die Tabelle kennt weitere Fälle, die Schleife der Karte endet aber nach 13 (0x6C923D). Gezeigt wird ein Ort, sobald
// der Held in seinem Sektor war.
struct CellPoint {
    int x, y;
};
inline const CellPoint* portals(size_t* count) {
    static const CellPoint kPortals[] = {{3357, 2459}, {2642, 3057}, {1343, 2239}, {2383, 4160}, {1393, 2832},
                                         {1860, 3496}, {3500, 3590}, {2455, 2010}, {1395, 1508}, {3132, 2220},
                                         {3291, 1397}, {4062, 2508}, {4625, 2489}};
    *count = sizeof(kPortals) / sizeof(kPortals[0]);
    return kPortals;
}

}  // namespace sacred::mapdata
