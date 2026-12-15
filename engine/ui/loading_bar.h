#pragma once
// Ladebalken des Originals mit Schrittnamen, wie dxDriver7_drawLoadingScreen (Sacred.exe 0x6468A0) ihn per GDI auf
// den Hintergrund zeichnet. Belegt an der GOG-Exe 2.28 (06.12.2026, docs/module-ui.md "Ladebildschirm"):
//   - Balken bei (105, 700), 813 x 35: links der gefüllte Teil aus RT_BITMAP 113 (rot), rechts der Rest aus
//     RT_BITMAP 112 (leer), je per BitBlt an derselben Stelle der Quelle (0x6469C1, 0x646A0E; Nummern aus dem
//     Aufruf 0x816E23: push 0x70, push 0x71).
//   - Breite des gefüllten Teils = 23 - ftol(Prozent * -7.67f), Prozent vorher auf 0 bis 100 begrenzt
//     (0x6468B9 bis 0x6468F9; Grenzen 0,0001 und 100,0001): 23 bei 0 %, 790 bei 100 %.
//   - Text: SetBkMode TRANSPARENT, Schrift Times New Roman, lfHeight 20, lfWeight 400, sonst 0 (0x646C51),
//     zuerst schwarz in SetRect(105, 700, 919, 735) um (2, 2) verschoben, dann in 0x00A5E8F8 (BGR, also
//     R 248, G 232, B 165) an der Stelle selbst, DrawTextA mit DT_CENTER | DT_VCENTER | DT_SINGLELINE (0x25).
// Gezeichnet wird hier mit denselben GDI-Aufrufen in ein Bild von 813 x 35, das die Oberfläche bei (105, 700) zeigt.
#include <string>

#include "core/image.h"

namespace sacred {

constexpr int kLoadingBarX = 105, kLoadingBarY = 700, kLoadingBarW = 813, kLoadingBarH = 35;

// Breite des gefüllten Teils in Pixeln für einen Fortschritt in Prozent (wie 0x6468B9).
int loading_bar_fill(float percent);

// Setzt den Balken aus full (RT_BITMAP 113) und empty (RT_BITMAP 112) zusammen und schreibt den Schrittnamen
// darüber. Fehlt ein Bild (leer), bleibt sein Teil schwarz.
Image compose_loading_bar(const Image& full, const Image& empty, float percent, const std::string& step);

// Schreibt den Schrittnamen in den fertigen Balken (Windows: GDI wie das Original, loading_bar_win32.cpp).
void draw_loading_text(Image& bar, const std::string& step);

}  // namespace sacred
