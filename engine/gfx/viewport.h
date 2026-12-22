#pragma once
// Abbildungen zwischen Auflösungen: ganzes Bild mit Rändern einpassen, virtuelle Oberfläche skalieren.
// Reine Rechnung ohne Fenster, getestet in tests/test_gfx.cpp.
#include "gfx/types.h"

namespace sacred {

// Größtes Rechteck mit dem Seitenverhältnis von src, das mittig in dst passt (schwarze Ränder oben/unten
// oder links/rechts). integer_only: nur ganzzahlige Vergrößerung (scharfe Pixel), falls mindestens 1x passt.
RectI fit_letterbox(int src_w, int src_h, int dst_w, int dst_h, bool integer_only = false);

// Verankerung eines Oberflächenelements. Das Original zeichnet die Oberfläche für 1024x768; auf breiteren
// Bildschirmen bleiben Elemente an ihrem Rand (Leiste unten mittig, Karte oben rechts), statt mit dem
// ganzen 4:3-Rechteck in die Mitte zu rutschen.
enum class Anchor : uint8_t { TopLeft, Top, TopRight, Left, Center, Right, BottomLeft, Bottom, BottomRight };

// Virtuelle Oberfläche (Vorgabe 1024x768) auf die echte Auflösung abgebildet: ein Faktor für beide Achsen
// (Seitenverhältnis der Elemente bleibt), das 4:3-Rechteck mittig. Die Welt zeichnet in voller Auflösung
// und braucht das nicht.
struct UiScale {
    int virt_w = 1024, virt_h = 768;
    int screen_w = 1024, screen_h = 768;
    float scale = 1;  // Bildschirmpixel je virtuellem Pixel
    float off_x = 0;  // Lage des mittigen virtuellen Rechtecks auf dem Bildschirm
    float off_y = 0;

    // Virtuelles Rechteck mittig (Anchor::Center) oder an einem Rand verankert auf den Bildschirm.
    RectF place(const RectF& virt, Anchor a = Anchor::Center) const;
    // Bildschirmpunkt (Maus) zurück in virtuelle Koordinaten des mittigen Rechtecks.
    void to_virtual(float sx, float sy, float& vx, float& vy) const;
};

// integer_scale: Faktor auf ganze Zahlen abrunden (scharf, aber kleiner), mindestens 1. max_scale > 0
// begrenzt den Faktor (Spieleinstellung "Oberflächengröße").
UiScale make_ui_scale(int screen_w, int screen_h, int virt_w = 1024, int virt_h = 768, bool integer_scale = false,
                      float max_scale = 0);

// Mouse position in the picture along one axis, from the window pixel under the pointer. It is the centre of that
// pixel: the renderers paint a pixel when its centre lies inside a shape, so the hit test has to ask about the same
// point. With the corner of the pixel, clicks on an edge miss by one at fractional scales. window and picture are the
// sizes of the client area and of the back buffer, equal except while the size changes.
float pointer_in_picture(int window_pixel, int window, int picture);
// The other way for things drawn at the pointer: the whole pixel that holds the position, so they stay sharp.
float pointer_pixel(float position);

}  // namespace sacred
