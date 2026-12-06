#pragma once
// Einträge des Hauptmenüs wie cUI_StaticText64FX::Draw (Sacred.exe 0x754900), belegt an der GOG-Exe 2.28
// (06.12.2026, docs/module-ui.md "Einträge des Hauptmenüs an der Exe"):
//   1. Schatten um (+4, +2) in 0xA0000000.
//   2. Grundschrift: die Farbe kommt aus fx_multiTexBase06.tga, in Bildschirmkoordinaten gelegt
//      (u = x / 512 + sin(0,024 t), v = y / 512 + sin(0,032 t)), maskiert mit der Glyphenform, Alpha-Mischung.
//   3. Schimmer: fx_multiTexGlow01.tga mit u = x / 512 + sin(0,033 t), v = y / 512 + sin(0,058 t), additiv.
//   4. Unter der Maus: Wert g springt auf 1 und sinkt danach um 2 je Sekunde; bei g > 0 fx_multiTexGlow02.tga
//      (UV wie 3) in Grau trunc(g * 16), 36 Kopien mit Versatz aus {-5, -3, -1, 1, 3, 5}, additiv.
// t ist die Zeit in Sekunden (Original: QueryPerformanceCounter seit Systemstart). Die Koordinaten x, y sind die
// der virtuellen Fläche 1024 x 768 (im Original Bildschirmpixel bei 1024 x 768), damit das Muster bei jeder
// Auflösung gleich liegt. Die Mischung der Texturen mit der Glyphenform rechnet die Engine auf der CPU, weil der
// Renderer nur eine Textur je Zeichenaufruf kennt; das Ergebnis geht als zwei Texturen je Eintrag an den Renderer.
#include <map>
#include <string>

#include "core/image.h"
#include "gfx/types.h"
#include "gfx/viewport.h"
#include "ui/text.h"

namespace sacred {

class Ui;
class Renderer;

// Verschiebung der Muster zur Zeit t (Durchgang 2 bzw. 3 und 4).
void menu_fx_shift_base(double t, double* du, double* dv);
void menu_fx_shift_glow(double t, double* du, double* dv);

// Farbe der Textur tex an der Stelle (u, v) mit Wiederholung, bilinear; tex darf nicht leer sein.
uint32_t sample_wrap(const Image& tex, double u, double v);

// Legt die Textur über die Maske: RGB aus tex an der virtuellen Stelle jedes Pixels, Alpha aus der Maske.
// mask: weiß mit Alpha (TextPainter::mask), (ox, oy) ihre Lage in Bildschirmpixeln; us bildet virtuell auf
// Bildschirm ab.
Image menu_fx_layer(const Image& mask, int ox, int oy, const UiScale& us, const Image& tex, double du, double dv);

class MenuFx {
public:
    // Die drei Texturen als Bilder (aus texture.pak); fehlt eine, zeichnet draw nichts und gibt false.
    void set_images(Image base06, Image glow01, Image glow02);
    bool ready() const { return !base_.empty() && !glow1_.empty() && !glow2_.empty(); }

    // Zeichnet einen Eintrag mit der Grundlinie vbaseline, mittig um vx (virtuell). key: eigener Platz je Eintrag
    // für die Texturen. glow: Wert g von Durchgang 4 (0 bis 1). alpha: Einblenden des Menüs.
    bool draw(Ui& ui, int key, const std::string& text, const TextStyle& st, float vx, float vbaseline, double t,
              float glow, float alpha);
    // Texturen freigeben (Renderer gewechselt).
    void drop(Renderer& r);

private:
    struct Slot {
        TextureId tex[3] = {0, 0, 0};
        int w = 0, h = 0;
    };
    Image base_, glow1_, glow2_;
    std::map<int, Slot> slots_;
};

}  // namespace sacred
