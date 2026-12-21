// Anzeige und Steuerung ohne Handtest: Fenstermodi, Skalierungsgrenzen, unscharfe Ränder (offscreen gezeichnet) und
// Eingaben über Fensternachrichten an ein eigenes Fenster. Läuft im Hintergrundmodus (SACRED_BACKGROUND=1, minimiert,
// ohne Fokus); nichts davon greift auf Maus, Tastatur oder Bildschirm des Benutzers zu (kein SendInput, kein
// ClipCursor).
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "check.h"
#include "core/background.h"
#include "core/file.h"
#include "core/image.h"
#include "gamedata/gamedata.h"
#include "gfx/soft_renderer.h"
#include "gfx/viewport.h"
#include "platform/window.h"
#include "ui/font.h"
#include "ui/frontend.h"
#include "ui/frontend_assets.h"
#include "ui/ui.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::string res_tag(int w, int h) {
    return std::to_string(w) + "x" + std::to_string(h);
}

// Mittlere Helligkeit (0..255) einer senkrechten Spalte des Bildes.
double column_luma(const Image& img, int x) {
    double sum = 0;
    for (int y = 0; y < img.height; ++y) {
        const uint32_t p = img.pixels[size_t(y) * size_t(img.width) + size_t(x)];
        sum += 0.299 * double((p >> 16) & 0xff) + 0.587 * double((p >> 8) & 0xff) + 0.114 * double(p & 0xff);
    }
    return sum / double(img.height);
}

// Mittlere Helligkeit eines Blocks von 5 x 5 Pixeln mit der linken oberen Ecke (x, y).
double block_luma(const Image& img, int x, int y) {
    double sum = 0;
    for (int j = 0; j < 5; ++j)
        for (int i = 0; i < 5; ++i) {
            const uint32_t p = img.pixels[size_t(y + j) * size_t(img.width) + size_t(x + i)];
            sum += 0.299 * double((p >> 16) & 0xff) + 0.587 * double((p >> 8) & 0xff) + 0.114 * double(p & 0xff);
        }
    return sum / 25.0;
}

double row_luma(const Image& img, int y) {
    double sum = 0;
    for (int x = 0; x < img.width; ++x) {
        const uint32_t p = img.pixels[size_t(y) * size_t(img.width) + size_t(x)];
        sum += 0.299 * double((p >> 16) & 0xff) + 0.587 * double((p >> 8) & 0xff) + 0.114 * double(p & 0xff);
    }
    return sum / double(img.width);
}

void pump(Window& w) {
    for (int i = 0; i < 3; ++i) w.pump_messages();
}

}  // namespace

// Fenster, randlos und Popup im Hintergrundmodus: die Zeichenfläche folgt dem gewünschten Modus, das Fenster bleibt
// außerhalb aller Bildschirme (Window::place).
SACRED_TEST(display_window_modes) {
    if (!background_mode()) {
        check(true, "nur im Hintergrundmodus (sonst würde das Fenster sichtbar umschalten): übersprungen");
        return;
    }
    const HWND before = GetForegroundWindow();
    Window w("sacred_test display", 640, 480, true);
    auto unseen = [&] {
        return MonitorFromWindow(w.handle(), MONITOR_DEFAULTTONULL) == nullptr && GetForegroundWindow() != w.handle();
    };
    check(unseen(), "Hintergrundmodus: außerhalb aller Bildschirme, ohne Fokus");
    check(!w.minimized(), "minimized() meldet false, damit weitergezeichnet wird");
    check(w.width() == 640 && w.height() == 480, "Start: Zeichenfläche 640x480");
    int mw = 0, mh = 0;
    w.monitor_size(mw, mh);
    w.set_borderless();
    check(w.width() == mw && w.height() == mh && w.take_resized(),
          "randlos: Zeichenfläche = Monitor " + res_tag(mw, mh) + ", gemeldet " + res_tag(w.width(), w.height()));
    w.set_windowed(1280, 720);
    check(w.width() == 1280 && w.height() == 720 && w.take_resized(), "zurück ins Fenster: 1280x720");
    w.set_popup(800, 600);
    check(w.width() == 800 && w.height() == 600, "Popup vor exklusivem Vollbild: 800x600");
    w.set_windowed(1280, 720);
    pump(w);
    check(unseen(), "nach allen Wechseln weiter außerhalb, ohne Fokus");
    check(GetForegroundWindow() == before, "Vordergrundfenster des Benutzers unverändert");
}

// Fenster und randlos am unsichtbaren Fenster (visible = false, also auch ohne Hintergrundmodus harmlos): Stil und
// Lage.
SACRED_TEST(display_window_style) {
    const HWND before = GetForegroundWindow();
    Window w("sacred_test style", 640, 480, false);
    HWND h = w.handle();
    w.set_borderless();
    const LONG style_b = GetWindowLongA(h, GWL_STYLE);
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoA(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
    RECT wr = {};
    if (IsIconic(h)) {  // minimiert (sollte bei unsichtbar nicht sein): Lage aus der Platzierung
        WINDOWPLACEMENT wp = {};
        wp.length = sizeof(wp);
        GetWindowPlacement(h, &wp);
        wr = wp.rcNormalPosition;
    } else {
        GetWindowRect(h, &wr);
    }
    check((style_b & WS_POPUP) && !(style_b & WS_CAPTION), "randlos: WS_POPUP ohne Titelleiste");
    check(EqualRect(&wr, &mi.rcMonitor) != FALSE, "randlos: Lage gleich rcMonitor");
    w.set_windowed(800, 600);
    const LONG style_w = GetWindowLongA(h, GWL_STYLE);
    RECT cr = {};
    GetClientRect(h, &cr);
    check((style_w & WS_CAPTION) && !(style_w & WS_POPUP), "Fenster: mit Titelleiste, ohne WS_POPUP");
    check(cr.right == 800 && cr.bottom == 600 && w.width() == 800 && w.height() == 600,
          "zurück im Fenster: Zeichenfläche 800x600");
    check(IsWindowVisible(h) == FALSE && GetForegroundWindow() == before, "bleibt unsichtbar, Vordergrund unverändert");
}

// Faktortabelle aus re-playbook Handbuch Abschnitt 22 (ganzzahlig an, virtuell 640x480 und 1024x768); "gebrochen"
// heißt weder auf- noch abrunden passt, dann gilt der Einpassfaktor.
SACRED_TEST(display_scale_table) {
    struct Row {
        int w, h;
        float s640, s1024;
    };
    const Row rows[] = {{800, 600, 1.0f, 0.78125f},   {1280, 720, 1.5f, 0.9375f},   {1366, 768, 1.6f, 1.0f},
                        {1600, 900, 2.0f, 1.0f},      {1920, 1080, 2.0f, 1.40625f}, {2000, 855, 1.78125f, 1.0f},
                        {2560, 1080, 2.0f, 1.40625f}, {2560, 1440, 3.0f, 2.0f},     {3440, 1440, 3.0f, 2.0f},
                        {3840, 2160, 4.0f, 3.0f}};
    int bad = 0;
    std::string detail;
    for (const Row& r : rows) {
        const float a = make_ui_scale(r.w, r.h, 640, 480, true, 0).scale;
        const float b = make_ui_scale(r.w, r.h, 1024, 768, true, 0).scale;
        if (std::fabs(a - r.s640) > 2e-3f || std::fabs(b - r.s1024) > 2e-3f) {
            ++bad;
            char t[96];
            std::snprintf(t, sizeof(t), " %dx%d: %.3f/%.3f statt %.3f/%.3f", r.w, r.h, double(a), double(b),
                          double(r.s640), double(r.s1024));
            detail += t;
        }
    }
    check(bad == 0, "Faktortabelle Handbuch 22, 10 Bildschirme x 2 virtuelle Größen" + detail);
}

// Maus zurück: Bildschirmpunkt -> virtuell -> gleiche Stelle, in Rand und Fläche, für breite, hohe und 4:3-Schirme.
SACRED_TEST(display_mouse_roundtrip) {
    const int res[][2] = {{1024, 768}, {1920, 1080}, {2560, 1080}, {1080, 1920}, {3840, 2160}};
    int bad = 0;
    for (const auto& r : res) {
        for (bool integer : {false, true}) {
            const UiScale us = make_ui_scale(r[0], r[1], 1024, 768, integer, 0);
            const float pts[][2] = {{0, 0}, {512, 384}, {1023, 767}, {100.5f, 700.25f}};
            for (const auto& p : pts) {
                const RectF s = us.place(RectF{p[0], p[1], 0, 0});
                float vx = 0, vy = 0;
                us.to_virtual(s.x, s.y, vx, vy);
                if (std::fabs(vx - p[0]) > 0.01f || std::fabs(vy - p[1]) > 0.01f) ++bad;
            }
        }
    }
    check(bad == 0, "5 Auflösungen, frei und ganzzahlig, 4 Punkte: virtuell -> Bildschirm -> virtuell ohne Abweichung");
}

// Mausfang als Entscheidung (nie ClipCursor im Test): reine Funktion und Zustand des Fensters über Nachrichten.
SACRED_TEST(display_mouse_capture) {
    int bad = 0;
    for (int m = 0; m < 32; ++m) {
        const bool allowed = m & 1, armed = m & 2, fg = m & 4, mini = m & 8, bg = m & 16;
        if (mouse_capture_wanted(allowed, armed, fg, mini, bg) != (allowed && armed && fg && !mini && !bg)) ++bad;
    }
    check(bad == 0 && mouse_capture_wanted(true, true, true, false, false),
          "Entscheidung: nur erlaubt, scharf, vorne, nicht minimiert, kein Hintergrundmodus");
    check(!mouse_capture_wanted(false, true, true, false, false), "im Menü (nicht erlaubt): frei");

    Window w("sacred_test capture", 320, 240, false);
    HWND h = w.handle();
    SendMessageA(h, WM_LBUTTONDOWN, MK_LBUTTON, 0);
    SendMessageA(h, WM_LBUTTONUP, 0, 0);
    check(!w.capture_armed(), "Menü: Klick schaltet nicht scharf");
    w.set_mouse_capture(true);
    check(!w.capture_armed(), "im Spiel: erst nach einem Klick scharf");
    SendMessageA(h, WM_LBUTTONDOWN, MK_LBUTTON, 0);
    SendMessageA(h, WM_LBUTTONUP, 0, 0);
    check(w.capture_armed(), "Klick schaltet scharf");
    SendMessageA(h, WM_ACTIVATE, WA_INACTIVE, 0);
    check(!w.capture_armed(), "WA_INACTIVE (Alt+Tab): frei");
    SendMessageA(h, WM_RBUTTONDOWN, MK_RBUTTON, 0);
    SendMessageA(h, WM_RBUTTONUP, 0, 0);
    check(w.capture_armed(), "rechter Klick schaltet auch scharf");
    SendMessageA(h, WM_KILLFOCUS, 0, 0);
    check(!w.capture_armed(), "WM_KILLFOCUS: frei");
    SendMessageA(h, WM_LBUTTONDOWN, MK_LBUTTON, 0);
    SendMessageA(h, WM_LBUTTONUP, 0, 0);
    SendMessageA(h, WM_ENTERSIZEMOVE, 0, 0);
    check(!w.capture_armed(), "WM_ENTERSIZEMOVE (Fenster ziehen): frei");
    SendMessageA(h, WM_LBUTTONDOWN, MK_LBUTTON, 0);
    SendMessageA(h, WM_LBUTTONUP, 0, 0);
    w.set_mouse_capture(false);
    check(!w.capture_armed(), "zurück ins Menü: frei");
    check(!w.mouse_clipped(), "unsichtbar und nicht vorne: ClipCursor nie gerufen");
    const RECT cr = w.client_screen_rect();
    check(cr.right - cr.left == 320 && cr.bottom - cr.top == 240, "Rechteck des Mausfangs = Zeichenfläche 320x240");
}

// Ränder ohne Spieldaten: das unscharfe Abbild ist ein Mittel über Blöcke (Schachbrett wird gleichmäßig grau),
// Durchsichtiges wird dunkles Blaugrau, und das Rechteck deckt den Schirm 4:3 und mittig.
SACRED_TEST(display_backdrop) {
    Image src(256, 192);
    for (int y = 0; y < 192; ++y)
        for (int x = 0; x < 256; ++x) src.at(x, y) = ((x / 2 + y / 2) & 1) ? 0xffffffffu : 0xff000000u;
    const Image bd = make_backdrop(src);
    int lo = 255, hi = 0;
    for (uint32_t p : bd.pixels) {
        lo = (std::min)(lo, int((p >> 8) & 255));
        hi = (std::max)(hi, int((p >> 8) & 255));
    }
    check(bd.width == 32 && bd.height == 24 && lo > 90 && hi < 165,
          "Schachbrett wird gleichmäßig grau (" + std::to_string(lo) + " bis " + std::to_string(hi) + ")");
    Image clear(64, 48);
    const uint32_t c = make_backdrop(clear).at(5, 5);
    check(c == 0xff101820u, "durchsichtig wird dunkles Blaugrau 16,24,32");
    const int res[][2] = {{2560, 1080}, {1080, 1920}, {1024, 768}, {3840, 2160}};
    int bad = 0;
    for (const auto& r : res) {
        const UiScale us = make_ui_scale(r[0], r[1]);
        const RectF f = backdrop_rect(us);
        const bool covers =
            f.x <= 0.01f && f.y <= 0.01f && f.x + f.w >= float(r[0]) - 0.01f && f.y + f.h >= float(r[1]) - 0.01f;
        const bool aspect = std::fabs(f.w * 3 - f.h * 4) < 0.5f;
        const bool centered =
            std::fabs(f.x * 2 + f.w - float(r[0])) < 0.5f && std::fabs(f.y * 2 + f.h - float(r[1])) < 0.5f;
        const RectF area = us.place(RectF{0, 0, 1024, 768});
        const bool edge = std::fabs(area.x - us.off_x) < 0.01f && std::fabs(area.y - us.off_y) < 0.01f;
        if (!(covers && aspect && centered && edge)) ++bad;
    }
    check(bad == 0, "Abbild deckt 21:9, hochkant, 4:3 und 4K ganz, 4:3 und mittig; Bildkante an off_x/off_y");
}

// Eingaben als Fensternachrichten (PostMessage an das eigene, unsichtbare Fenster): Maus, Tasten, Text, Alt+Enter.
SACRED_TEST(display_input_messages) {
    Window w("sacred_test input", 320, 240, false);
    HWND h = w.handle();
    PostMessageA(h, WM_MOUSEMOVE, 0, MAKELPARAM(123, 45));
    PostMessageA(h, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(123, 45));
    pump(w);
    check(w.mouse_seen() && w.mouse_x() == 123 && w.mouse_y() == 45 && w.mouse_left(),
          "Maus: Lage 123,45 und linke Taste");
    PostMessageA(h, WM_LBUTTONUP, 0, MAKELPARAM(123, 45));
    PostMessageA(h, WM_RBUTTONDOWN, MK_RBUTTON, MAKELPARAM(10, 20));
    pump(w);
    check(!w.mouse_left() && w.mouse_right(), "linke los, rechte gedrückt");
    PostMessageA(h, WM_RBUTTONUP, 0, 0);
    PostMessageA(h, WM_KEYDOWN, 'I', 0);
    pump(w);
    check(!w.mouse_right() && w.key_down('I'), "Taste I gedrückt (Inventar)");
    PostMessageA(h, WM_KEYUP, 'I', LPARAM(0xC0000001u));
    pump(w);
    check(!w.key_down('I'), "Taste I losgelassen");
    // TranslateMessage hat aus der Taste I ein Zeichen "i" gemacht (wie beim echten Tippen): erst abholen.
    check(w.take_typed() == "i", "Taste I ergibt auch das Zeichen i (TranslateMessage)");
    // Getippter Text: ANSI-Fenster, Zeichen in der Codepage des Systems, ankommen muss UTF-8.
    PostMessageA(h, WM_CHAR, 'a', 0);
    PostMessageA(h, WM_CHAR, 0x08, 0);  // Rücktaste bleibt Taste, nicht Text
    const bool cp1252 = GetACP() == 1252;
    if (cp1252) PostMessageA(h, WM_CHAR, 0xE4, 0);  // ä
    pump(w);
    const std::string typed = w.take_typed();
    check(typed == (cp1252 ? std::string("a\xc3\xa4") : std::string("a")),
          std::string("Text: \"a") + (cp1252 ? "ä" : "") + "\" als UTF-8, Steuerzeichen ausgelassen");
    // Alt+Enter: nur Umschalten, Enter bleibt los; Esc schließt nur, wenn erlaubt.
    w.set_escape_closes(false);
    PostMessageA(h, WM_SYSKEYDOWN, VK_RETURN, LPARAM(1) << 29);
    PostMessageA(h, WM_KEYDOWN, VK_ESCAPE, 0);
    pump(w);
    check(w.take_fullscreen_toggle() && !w.key_down(VK_RETURN) && w.key_down(VK_ESCAPE) && w.pump_messages(),
          "Alt+Enter schaltet um, Enter nicht gedrückt; Esc ist Taste, Fenster bleibt offen");
    check(SendMessageA(h, WM_SYSCHAR, VK_RETURN, LPARAM(1) << 29) == 0,
          "WM_SYSCHAR für Alt+Enter verschluckt (kein Warnton)");
    PostMessageA(h, WM_SYSKEYDOWN, VK_RETURN, (LPARAM(1) << 29) | (LPARAM(1) << 30));
    pump(w);
    check(!w.take_fullscreen_toggle(), "Alt+Enter gehalten: kein zweites Umschalten");
    PostMessageA(h, WM_KEYDOWN, VK_RETURN, 0);
    pump(w);
    check(w.key_down(VK_RETURN), "Enter allein bleibt eine Taste");
    // Mausrad: kleine Schritte (Touchpad) sammeln sich, nichts geht verloren.
    PostMessageA(h, WM_MOUSEWHEEL, MAKEWPARAM(0, 30), 0);
    PostMessageA(h, WM_MOUSEWHEEL, MAKEWPARAM(0, 30), 0);
    PostMessageA(h, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), 0);
    pump(w);
    check(w.take_wheel() == 180 && w.take_wheel() == 0, "Mausrad: 30 + 30 + 120 = 180, danach 0");
    // Fokusverlust lässt alles los, auch Alt (sonst hingen Tasten nach Alt+Tab).
    PostMessageA(h, WM_SYSKEYDOWN, VK_MENU, LPARAM(1) << 29);
    pump(w);
    check(w.key_down(VK_MENU), "Alt gedrückt");
    SendMessageA(h, WM_KILLFOCUS, 0, 0);
    check(
        !w.key_down(VK_ESCAPE) && !w.key_down(VK_MENU) && !w.key_down(VK_RETURN) && !w.mouse_left() && !w.mouse_right(),
        "Fokusverlust: alle Tasten los, auch Alt");
}

// Skalierung über viele Auflösungen: ganzzahlig nur, wenn es höchstens 10 % übersteht und höchstens 25 % verkleinert,
// sonst der gebrochene Einpassfaktor; die Fläche sitzt immer mittig.
SACRED_TEST(display_scale_limits) {
    const int res[][2] = {{800, 600},   {1024, 768},  {1280, 720},  {1280, 960},  {1366, 768},
                          {1600, 900},  {1600, 1200}, {1920, 1080}, {1920, 1200}, {2560, 1080},
                          {2560, 1440}, {2560, 1600}, {3440, 1440}, {3840, 1600}, {3840, 2160},
                          {5120, 1440}, {5120, 2880}, {7680, 4320}, {1080, 1920}, {1440, 2560}};
    int bad = 0;
    std::string detail;
    for (const auto& r : res) {
        const int w = r[0], h = r[1];
        const UiScale fit = make_ui_scale(w, h, 1024, 768, false, 0);
        const UiScale in = make_ui_scale(w, h, 1024, 768, true, 0);
        const float s = in.scale;
        const bool whole = std::fabs(s - std::round(s)) < 1e-4f;
        const bool overflow_ok = 1024 * s <= float(w) * 1.1f + 0.5f && 768 * s <= float(h) * 1.1f + 0.5f;
        bool ok = overflow_ok;
        if (fit.scale >= 1) {
            if (whole)
                ok = ok && s >= fit.scale * 0.75f - 1e-4f;  // höchstens 25 % kleiner
            else
                ok = ok && std::fabs(s - fit.scale) < 1e-4f &&
                     std::floor(fit.scale) < fit.scale * 0.75f;  // sonst gebrochen
        }
        const bool centered =
            std::fabs(in.off_x * 2 + 1024 * s - float(w)) < 1 && std::fabs(in.off_y * 2 + 768 * s - float(h)) < 1;
        if (!(ok && centered)) {
            ++bad;
            char b[96];
            std::snprintf(b, sizeof(b), " %dx%d:%.3f", w, h, double(s));
            detail += b;
        }
    }
    check(bad == 0, "20 Auflösungen von 800x600 bis 8K und hochkant: Grenzen eingehalten, mittig" + detail);
}

// Unscharfe Ränder: Hauptmenü offscreen im Software-Renderer gezeichnet. Breite und hohe Schirme haben neben der
// 4:3-Fläche ein abgedunkeltes, unscharfes Abbild (nicht schwarz, dunkler als die Mitte), 4:3 hat keinen Rand.
SACRED_TEST_DATA(display_menu_borders) {
    Vfs vfs(game_dir, "");
    static FontLibrary fonts;
    static bool fonts_added = false;
    if (!fonts_added) {
        fonts_added = true;
        fonts.add(path_join(game_dir, "font/ANTQS__.TTF"));
        fonts.add(path_join(game_dir, "font/CAROLING.TTF"));
    }
    const GameData gd = GameData::load(vfs);
    TextureArchive tex(vfs.require("PAK/texture.pak"));
    const int res[][2] = {{2560, 1080}, {1080, 1350}, {1024, 768}, {3200, 1800}};
    for (const auto& r : res) {
        const int w = r[0], h = r[1];
        SoftRenderer soft(w, h);
        FrontendAssets assets(vfs, soft, tex);
        FontCache cache;
        FrontendData data;
        data.texts = &gd.texts;
        Frontend fe(Look::Sacred, cache, data);
        fe.set_assets(&assets);
        UiInput in;
        in.dt = 0.02;
        soft.begin_frame(0xff000000u);
        fe.frame(&soft, w, h, in);
        Image img;
        soft.end_frame(&img);
        const UiScale us = fe.ui_scale(w, h);
        const std::string tag = res_tag(w, h);
        if (us.off_x > 8 && us.off_y > 8) {
            // Rand auf beiden Achsen (Faktor gedeckelt): der Schatten läuft um die Ecke, ohne abzubrechen.
            const int clear = int(64 * us.scale) + 8;
            const double corner = block_luma(img, int(us.off_x) - 8, int(us.off_y) - 8);
            const double away = block_luma(img, int(us.off_x) - clear, int(us.off_y) - clear);
            check(corner < away * 0.6, tag + ": Schatten in der Ecke abgeschnitten (" + std::to_string(int(corner)) +
                                           " gegen " + std::to_string(int(away)) + ")");
        }
        if (us.off_x > 8) {
            const double edge = column_luma(img, 2), mid = column_luma(img, w / 2);
            check(edge > 3 && edge < mid, tag + ": Rand links nicht schwarz und dunkler als die Mitte (" +
                                              std::to_string(int(edge)) + " < " + std::to_string(int(mid)) + ")");
        } else if (us.off_y > 8) {
            const double edge = row_luma(img, 2), mid = row_luma(img, h / 2);
            check(edge > 3 && edge < mid, tag + ": Rand oben nicht schwarz und dunkler als die Mitte (" +
                                              std::to_string(int(edge)) + " < " + std::to_string(int(mid)) + ")");
        } else {
            check(column_luma(img, 2) > 3, tag + ": 4:3 füllt den Schirm, kein Rand nötig");
        }
    }
}
