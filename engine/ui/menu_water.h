#pragma once
// Bewegtes Wasser der Menüs (cConsoleFX des Originals), gezeichnet vor dem Hintergrundbild, das dort, wo
// es durchsichtig ist, das Wasser zeigt.
//
// Alle Regeln aus OpenSacred docs/re/menus.md, "The water" (dort am Code der GOG-Exe belegt: Aufbau
// 0x75E6E0, Schritt 0x75EF40, Zeichnen 0x75ED40, Tropfen 0x75F7D0; hier übernommen, also vermutet):
//   - Gitter 64 x 64, x und z von -32 bis 32 in Schritten von 64/63, Zeile 0 der ferne Rand, je eine Höhe.
//   - Welt: um X um B gedreht, um D entlang z verschoben; Kamera bei (0, -C, 0) blickt zum Ursprung, Z
//     zeigt den Bildschirm hinab, waagerechter Winkel A Grad, senkrechter 0,75 A, über den ganzen Bildschirm.
//     Hauptmenü (A, B, C, D) = (45, 1,43, 77,5, 14,4), Heldenwahl (69,7, 1,63, 47,9, 12,4).
//     Nachgerechnet: die Mitte des Hauptmenü-Gitters fällt auf Zeile 619, der ferne Rand auf 499 (wie dort).
//   - Nur Punkte mit (Spalte - 32)² + (Zeile - 32)² < 825 bewegen sich.
//   - 30 Schritte je Sekunde: Geschwindigkeit verliert ein Hundertstel, solange sie über 0,003 liegt,
//     gewinnt ein Viertel der Differenz zwischen dem Mittel der Nachbarn (die vier daneben je 1/6, die vier
//     über Eck je 1/12) und der eigenen Höhe; dann gewinnt jede Höhe ihre Geschwindigkeit weniger dem
//     Mittel über das Gitter.
//   - Tropfen nach einer Uhr der echten Zeit, zuerst beim ersten Schritt, dann alle 1,5 + 2,5 r Sekunden;
//     Zeile 57, Spalte floor(64 (0,3 + 0,4 r)), Geschwindigkeit -0,15 am Punkt, -0,075 an den vier daneben,
//     -0,0325 an den vier über Eck.
//   - Drei Durchgänge ohne Tiefentest, gemischt nach Alpha: Grund (gebrochen), Spiegelbild (verschoben),
//     Glanz (additiv, Grau 196 / (k + 1), k = floor(4 Fläche²) der verschobenen Zelle, ab k = 16 schwarz).
// Eigene Festlegung: die Vorzeichen der Höhendifferenzen in der Normale (dort offen) und ein eigener
// Zufallsgenerator (Tests sind damit wiederholbar).
#include <cstdint>
#include <vector>

#include "gfx/types.h"

namespace sacred {

class Ui;

struct WaterCamera {
    float angle_deg = 45;    // A
    float tilt = 1.43f;      // B, Bogenmaß
    float distance = 77.5f;  // C
    float shift = 14.4f;     // D
};

WaterCamera water_camera_main();
WaterCamera water_camera_choice();

class MenuWater {
public:
    static constexpr int kSize = 64;

    explicit MenuWater(uint32_t seed = 12345);

    void set_camera(const WaterCamera& c) { cam_ = c; }
    const WaterCamera& camera() const { return cam_; }

    // Rückt um dt Sekunden vor (feste Schritte zu 1/30 s). Gibt die Zahl der neuen Tropfen zurück;
    // last_drop_column() nennt die Spalte des letzten (für das Panorama seines Tons).
    int update(double dt);
    int last_drop_column() const { return last_drop_col_; }
    void drop(int row, int col);
    void step();  // ein Schritt zu 1/30 s

    float height(int row, int col) const { return h_[size_t(row) * kSize + size_t(col)]; }
    bool moving(int row, int col) const;

    // Gitterpunkt (Weltkoordinaten vor der Drehung) in virtuelle 1024x768.
    void project(float x, float y, float z, float* sx, float* sy) const;
    // Virtuelle Zeile eines Gitterpunkts ohne Höhe (für Tests).
    float row_screen_y(int row, int col) const;

    // Zeichnet die drei Durchgänge in das virtuelle 1024x768-Rechteck (beschnitten darauf). ref 0: ohne
    // Spiegelbild.
    void draw(Ui& ui, TextureId bed, TextureId ref) const;

private:
    float grid_x(int col) const { return -32.0f + float(col) * 64.0f / 63.0f; }
    float grid_z(int row) const { return -32.0f + float(row) * 64.0f / 63.0f; }
    float random01();

    WaterCamera cam_;
    std::vector<float> h_, v_;
    double clock_ = 0;      // Sekunden seit Beginn
    double next_drop_ = 0;  // Uhrzeit des nächsten Tropfens
    double pending_ = 0;    // noch nicht verarbeitete Zeit
    bool started_ = false;
    uint32_t rng_;
    int last_drop_col_ = 32;
};

}  // namespace sacred
