// Anzeige und Steuerung ohne Handtest: Fenstermodi, Skalierungsgrenzen, unscharfe Ränder (offscreen gezeichnet) und
// Eingaben über Fensternachrichten an ein eigenes Fenster. Läuft im Hintergrundmodus (SACRED_BACKGROUND=1, minimiert,
// ohne Fokus); nichts davon greift auf Maus, Tastatur oder Bildschirm des Benutzers zu (kein SendInput, kein ClipCursor).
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

std::string res_tag(int w, int h) { return std::to_string(w) + "x" + std::to_string(h); }

// Mittlere Helligkeit (0..255) einer senkrechten Spalte des Bildes.
double column_luma(const Image& img, int x) {
    double sum = 0;
    for (int y = 0; y < img.height; ++y) {
        const uint32_t p = img.pixels[size_t(y) * size_t(img.width) + size_t(x)];
        sum += 0.299 * double((p >> 16) & 0xff) + 0.587 * double((p >> 8) & 0xff) + 0.114 * double(p & 0xff);
    }
    return sum / double(img.height);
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

// Fenster, randlos und Popup am minimierten Fenster des Hintergrundmodus: die Zeichenfläche folgt dem gewünschten Modus,
// ohne dass das Fenster hochkommt (Window::place, SetWindowPlacement-Zweig).
SACRED_TEST(display_window_modes) {
    if (!background_mode()) {
        check(true, "nur im Hintergrundmodus (sonst würde das Fenster sichtbar umschalten): übersprungen");
        return;
    }
    Window w("sacred_test display", 640, 480, true);
    check(IsIconic(w.handle()) != FALSE && GetForegroundWindow() != w.handle(), "Hintergrundmodus: minimiert, ohne Fokus");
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
    check(IsIconic(w.handle()) != FALSE && GetForegroundWindow() != w.handle(), "nach allen Wechseln weiter minimiert, ohne Fokus");
}

// Eingaben als Fensternachrichten (PostMessage an das eigene, unsichtbare Fenster): Maus, Tasten, Text, Alt+Enter.
SACRED_TEST(display_input_messages) {
    Window w("sacred_test input", 320, 240, false);
    HWND h = w.handle();
    PostMessageA(h, WM_MOUSEMOVE, 0, MAKELPARAM(123, 45));
    PostMessageA(h, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(123, 45));
    pump(w);
    check(w.mouse_seen() && w.mouse_x() == 123 && w.mouse_y() == 45 && w.mouse_left(), "Maus: Lage 123,45 und linke Taste");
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
    // Fokusverlust lässt alles los (sonst hingen Tasten nach Alt+Tab).
    SendMessageA(h, WM_KILLFOCUS, 0, 0);
    check(!w.key_down(VK_ESCAPE) && !w.mouse_left() && !w.mouse_right(), "Fokusverlust: alle Tasten los");
}

// Skalierung über viele Auflösungen: ganzzahlig nur, wenn es höchstens 10 % übersteht und höchstens 25 % verkleinert,
// sonst der gebrochene Einpassfaktor; die Fläche sitzt immer mittig.
SACRED_TEST(display_scale_limits) {
    const int res[][2] = {{800, 600},   {1024, 768},  {1280, 720},  {1280, 960},  {1366, 768},  {1600, 900},
                          {1600, 1200}, {1920, 1080}, {1920, 1200}, {2560, 1080}, {2560, 1440}, {2560, 1600},
                          {3440, 1440}, {3840, 1600}, {3840, 2160}, {5120, 1440}, {5120, 2880}, {7680, 4320},
                          {1080, 1920}, {1440, 2560}};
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
            if (whole) ok = ok && s >= fit.scale * 0.75f - 1e-4f;                                   // höchstens 25 % kleiner
            else ok = ok && std::fabs(s - fit.scale) < 1e-4f && std::floor(fit.scale) < fit.scale * 0.75f;  // sonst gebrochen
        }
        const bool centered = std::fabs(in.off_x * 2 + 1024 * s - float(w)) < 1 && std::fabs(in.off_y * 2 + 768 * s - float(h)) < 1;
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
    const int res[][2] = {{2560, 1080}, {1080, 1350}, {1024, 768}};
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
