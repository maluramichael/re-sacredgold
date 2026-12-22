#include "gfx/viewport.h"

#include <cmath>

namespace sacred {

const char* window_mode_name(WindowMode m) {
    switch (m) {
        case WindowMode::Windowed:
            return "Fenster";
        case WindowMode::Borderless:
            return "randlos";
        case WindowMode::Exclusive:
            return "exklusiv";
    }
    return "?";
}

RectI fit_letterbox(int src_w, int src_h, int dst_w, int dst_h, bool integer_only) {
    RectI r;
    if (src_w <= 0 || src_h <= 0 || dst_w <= 0 || dst_h <= 0) return r;
    // Ganzzahlig über Kreuzprodukt vergleichen: kein Rundungsfehler bei gleichem Seitenverhältnis.
    if (int64_t(dst_w) * src_h <= int64_t(dst_h) * src_w) {
        r.w = dst_w;
        r.h = int((int64_t(dst_w) * src_h + src_w / 2) / src_w);
    } else {
        r.h = dst_h;
        r.w = int((int64_t(dst_h) * src_w + src_h / 2) / src_h);
    }
    if (integer_only) {
        const int k = (dst_w / src_w) < (dst_h / src_h) ? (dst_w / src_w) : (dst_h / src_h);
        if (k >= 1) {
            r.w = src_w * k;
            r.h = src_h * k;
        }
    }
    r.x = (dst_w - r.w) / 2;
    r.y = (dst_h - r.h) / 2;
    return r;
}

UiScale make_ui_scale(int screen_w, int screen_h, int virt_w, int virt_h, bool integer_scale, float max_scale) {
    UiScale u;
    u.virt_w = virt_w > 0 ? virt_w : 1024;
    u.virt_h = virt_h > 0 ? virt_h : 768;
    u.screen_w = screen_w;
    u.screen_h = screen_h;
    const float sx = float(screen_w) / float(u.virt_w), sy = float(screen_h) / float(u.virt_h);
    float s = sx < sy ? sx : sy;
    if (max_scale > 0 && s > max_scale) s = max_scale;
    // Ganzzahlig: auf den nächsten ganzen Faktor runden (1,875 bei 1440 Zeilen wird 2, nicht 1). Aufrunden nur,
    // solange die virtuelle Fläche höchstens rund 10 % über den Bildschirm ragt (dann fallen nur Ränder des
    // Hintergrunds weg), sonst abrunden. Würde das Abrunden das Bild um mehr als ein Viertel verkleinern (1920x1080:
    // 1 statt 1,41), bleibt der gebrochene Faktor (25-%-Grenze wie re-gruntz fit_view, re-playbook Abschnitt 5).
    // Unter 1 bleibt der Faktor, wie er ist.
    if (integer_scale && s >= 1) {
        const float up = std::floor(s + 0.5f);
        const bool fits =
            float(u.virt_w) * up <= float(screen_w) * 1.1f && float(u.virt_h) * up <= float(screen_h) * 1.1f;
        const float whole = up > std::floor(s) && fits ? up : std::floor(s);
        if (whole >= s * 0.75f) s = whole;
        if (max_scale > 0 && s > max_scale) s = max_scale;  // ganzzahlig rundet nie über den Höchstfaktor
    }
    u.scale = s > 0 ? s : 1;
    u.off_x = (float(screen_w) - float(u.virt_w) * u.scale) * 0.5f;
    u.off_y = (float(screen_h) - float(u.virt_h) * u.scale) * 0.5f;
    return u;
}

RectF UiScale::place(const RectF& v, Anchor a) const {
    // Bezugspunkt im virtuellen Rechteck und auf dem Bildschirm: Ecke, Kantenmitte oder Mitte.
    const int ax = (a == Anchor::TopLeft || a == Anchor::Left || a == Anchor::BottomLeft)      ? 0
                   : (a == Anchor::TopRight || a == Anchor::Right || a == Anchor::BottomRight) ? 2
                                                                                               : 1;
    const int ay = (a == Anchor::TopLeft || a == Anchor::Top || a == Anchor::TopRight)            ? 0
                   : (a == Anchor::BottomLeft || a == Anchor::Bottom || a == Anchor::BottomRight) ? 2
                                                                                                  : 1;
    const float vx = float(virt_w) * float(ax) * 0.5f, vy = float(virt_h) * float(ay) * 0.5f;
    const float bx = float(screen_w) * float(ax) * 0.5f, by = float(screen_h) * float(ay) * 0.5f;
    // Mitte: der Bezugspunkt der Mitte fällt mit dem mittigen Rechteck zusammen (off_x/off_y), an den
    // Rändern wandert das Element mit dem Rand.
    RectF r;
    r.x = bx + (v.x - vx) * scale;
    r.y = by + (v.y - vy) * scale;
    r.w = v.w * scale;
    r.h = v.h * scale;
    return r;
}

void UiScale::to_virtual(float sx, float sy, float& vx, float& vy) const {
    vx = (sx - off_x) / scale;
    vy = (sy - off_y) / scale;
}

float pointer_in_picture(int window_pixel, int window, int picture) {
    return (float(window_pixel) + 0.5f) * float(picture) / float(window > 0 ? window : 1);
}

float pointer_pixel(float position) {
    return std::floor(position);
}

}  // namespace sacred
