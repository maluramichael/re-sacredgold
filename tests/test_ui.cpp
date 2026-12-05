// Oberfläche (engine/ui, Meilenstein 10): Ladebilder, Schriften rastern und messen, Abbildung der virtuellen
// 1024x768 auf beliebige Auflösungen (dieselben Klickpunkte treffen dieselben Knöpfe), Menüablauf ohne
// Fenster, Einstellungsdatei, Wasser der Menüs, Kamera der Heldenwahl, Hintergrundkacheln.
// Spieltexte stehen nicht im Quelltext (nur Kennungen und Längen).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <memory>
#include <string>
#include <vector>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "gamedata/gamedata.h"
#include "ui/bmp.h"
#include "ui/font.h"
#include "ui/frontend.h"
#include "ui/frontend_assets.h"
#include "ui/hero_figures.h"
#include "ui/menu_water.h"
#include "ui/settings.h"
#include "ui/text.h"
#include "ui/ui.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::string num(double v) {
    char b[32];
    std::snprintf(b, sizeof(b), "%.2f", v);
    return b;
}

// Schriften einmal je Prozess anmelden.
FontLibrary& fonts_registered(const std::string& game_dir) {
    static FontLibrary lib;
    static bool done = false;
    if (!done) {
        done = true;
        lib.add(path_join(game_dir, "font/ANTQS__.TTF"));
        lib.add(path_join(game_dir, "font/CAROLING.TTF"));
    }
    return lib;
}

const GameData& game_data(const std::string& game_dir) {
    static std::unique_ptr<GameData> g;
    if (!g) {
        Vfs vfs(game_dir, "");
        g = std::make_unique<GameData>(GameData::load(vfs));
    }
    return *g;
}

// Ein Klick (Druck in einem Bild, Loslassen im nächsten) an einen Bildschirmpunkt.
void click(Frontend& fe, int w, int h, float sx, float sy) {
    UiInput in;
    in.mouse_x = sx;
    in.mouse_y = sy;
    in.dt = 0.02;
    fe.frame(nullptr, w, h, in);  // Maus darüber
    in.mouse_down = in.mouse_pressed = true;
    fe.frame(nullptr, w, h, in);
    in.mouse_down = in.mouse_pressed = false;
    in.mouse_released = true;
    fe.frame(nullptr, w, h, in);
}

// Klick auf die Mitte eines virtuellen Rechtecks.
void click_virtual(Frontend& fe, int w, int h, const RectF& v) {
    const RectF s = fe.ui_scale(w, h).place(RectF{v.x + v.w / 2, v.y + v.h / 2, 0, 0});
    click(fe, w, h, s.x, s.y);
}

void key(Frontend& fe, bool escape, bool enter = false) {
    UiInput in;
    in.dt = 0.02;
    in.key_escape = escape;
    in.key_enter = enter;
    fe.frame(nullptr, 1024, 768, in);
}

bool has_event(const std::vector<FrontendEvent>& ev, FrontendEvent::Kind k) {
    for (const FrontendEvent& e : ev)
        if (e.kind == k) return true;
    return false;
}

}  // namespace

SACRED_TEST_DATA(ui_bmp_loading) {
    // OpenSacred docs/02 §11: 1024x768, 24 Bit, Zeilen von unten.
    const char* files[] = {"PAK/loading0.bmp", "PAK/loading1.bmp", "PAK/LoadingUW00.bmp",
                           "PAK/LoadingUW01.bmp", "PAK/loadgame.bmp", "PAK/savegame.bmp"};
    for (const char* f : files) {
        const std::string p = path_join(game_dir, f);
        if (!file_exists(p)) {
            check(false, std::string(f) + " fehlt");
            continue;
        }
        const std::vector<uint8_t> raw = read_file(p);
        const Image img = decode_bmp(ByteView(raw.data(), raw.size()));
        uint64_t sum = 0;
        for (uint32_t px : img.pixels) sum += ((px >> 16) & 255) + ((px >> 8) & 255) + (px & 255);
        check(img.width == 1024 && img.height == 768 && raw[28] == 24,
              std::string(f) + ": 1024x768, 24 Bit (" + std::to_string(img.width) + "x" + std::to_string(img.height) +
                  ", " + std::to_string(raw[28]) + " Bit, " + std::to_string(raw.size()) + " Byte)");
        check(sum > 0 && (img.pixels[0] >> 24) == 255, std::string(f) + ": nicht leer, Alpha 255");
    }
    // Kleines künstliches BMP: 16 Bit 5-5-5 und Zeilen von oben.
    std::vector<uint8_t> b(54 + 4, 0);
    b[0] = 'B';
    b[1] = 'M';
    b[10] = 54;
    b[14] = 40;
    b[18] = 2;                  // Breite 2
    b[22] = 0xff; b[23] = 0xff; b[24] = 0xff; b[25] = 0xff;  // Höhe -1
    b[26] = 1;
    b[28] = 16;
    b[54] = 0x00; b[55] = 0x7c;  // rot voll
    b[56] = 0x1f; b[57] = 0x00;  // blau voll
    const Image t = decode_bmp(ByteView(b.data(), b.size()));
    check(t.width == 2 && t.height == 1 && t.pixels[0] == 0xffff0000u && t.pixels[1] == 0xff0000ffu,
          "BMP 16 Bit 5-5-5, Zeilen von oben");
    bool threw = false;
    try {
        decode_bmp(ByteView(b.data(), 20));
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "zu kurzes BMP wirft");
}

SACRED_TEST_DATA(ui_font_textures) {
    // Bitmap-Schriften in texture.pak: FONT_SYSTEM (Satz 19) echt, FONT_TTF01..32 einfarbige Platzhalter.
    TextureArchive tex(path_join(game_dir, "PAK/texture.pak"));
    const int sys = tex.find("FONT_SYSTEM.TGA");
    check(sys == 19 && tex.info(19).width == 256 && tex.info(19).height == 256, "FONT_SYSTEM.TGA ist Satz 19, 256x256");
    int placeholders = 0;
    for (int k = 1; k <= 32; ++k) {
        char name[32];
        std::snprintf(name, sizeof(name), "FONT_TTF%02d.TGA", k);
        const int i = tex.find(name);
        if (i < 0) continue;
        const Image img = tex.decode(uint32_t(i));
        bool uniform = !img.empty();
        for (uint32_t p : img.pixels) uniform = uniform && p == 0xffccccccu;
        placeholders += uniform ? 1 : 0;
    }
    check(placeholders == 32, "FONT_TTF01..32 sind 32 einfarbige Platzhalter (0xFCCC): " + std::to_string(placeholders));
    const Image s = tex.decode(uint32_t(sys));
    int opaque = 0, clear = 0;
    for (uint32_t p : s.pixels) {
        opaque += (p >> 24) == 255;
        clear += (p >> 24) == 0;
    }
    check(opaque + clear == 256 * 256 && opaque > 0 && clear > 0,
          "FONT_SYSTEM: nur Alpha 0 und 255 (" + std::to_string(opaque) + " / " + std::to_string(clear) + ")");
}

SACRED_TEST_DATA(ui_fonts_raster) {
    FontLibrary& lib = fonts_registered(game_dir);
    check(lib.count() == 2, "beide TTF mit FR_PRIVATE angemeldet");
    check(original_font_pixels(1) == 17 && original_font_pixels(3) == 21 && original_font_pixels(4) == 27 &&
              original_font_pixels(7) == 11,
          "Pixelgrößen der Schrifttabelle 17, 21, 27, 11");
    FontCache cache;
    GlyphFont& ant = cache.get(FontFace::Antiqua, 17);
    GlyphFont& car = cache.get(FontFace::Carolingia, 29);
    check(ant.face_found() && car.face_found(), "GDI findet AntiquaSSK und Carolingia");
    check(ant.line_height() == 20, "AntiquaSSK 17 Pixel: tmHeight 20 wie das Original (" +
                                       std::to_string(ant.line_height()) + ")");
    check(ant.space_width() == 5, "Leerzeichen tmHeight/4 = 5");
    const Glyph& a = ant.glyph('A');
    check(a.page >= 0 && a.src.w > 4 && a.src.h > 8 && a.advance > 6, "Glyphe A gerastert");
    // Glättung: Zwischenwerte der Deckung.
    int mid = 0;
    const Image& page = ant.page(size_t(a.page));
    for (int y = 0; y < a.src.h; ++y)
        for (int x = 0; x < a.src.w; ++x) {
            const uint32_t al = page.at(a.src.x + x, a.src.y + y) >> 24;
            mid += (al > 16 && al < 240) ? 1 : 0;
        }
    check(mid > 4, "Glyphe geglättet (" + std::to_string(mid) + " Zwischenwerte)");
    check(ant.glyph(0xE4).page >= 0 && ant.glyph(0xDF).page >= 0, "Umlaut und ß vorhanden");

    TextPainter tp(cache);
    TextStyle menu;
    menu.face = FontFace::Carolingia;
    menu.size = float(original_font_pixels(4));
    const float w1 = tp.width("Ancaria Campaign", menu, 1.0f);
    const float w2 = tp.width("Ancaria Campaign", menu, 2.0f);
    const float w4 = tp.width("Ancaria Campaign", menu, 2.8125f);
    // Original: Spalten 395 bis 628 (OpenSacred menus.md, 233 Pixel), mit Schrift 4 und der Schrittregel
    // (Breite + 1 je Buchstabe, Leerzeichen tmHeight/4).
    check(std::fabs(w1 - 233) <= 3, "Breite \"Ancaria Campaign\" Carolingia 27: " + num(w1) + " (Original 233)");
    check(std::fabs(w2 / w1 - 2) < 0.12 && std::fabs(w4 / w1 - 2.8125) < 0.2,
          "Breite wächst mit dem Faktor (2x " + num(w2 / w1) + ", 4K " + num(w4 / w1) + ")");
    TextStyle f1;
    check(tp.width("Strength", f1, 1) < tp.width("Strength Endurance", f1, 1), "längerer Text breiter");
    check(std::fabs(tp.width("a<colorw=FFFFFF80>b", f1, 1) - tp.width("ab", f1, 1)) < 0.01f, "Farbmarken ohne Breite");
    check(strip_tags("x<colorw=FFFFFF80>y z") == "xy z", "strip_tags");
    // Umbruch und Blocksatz an einer Klassenbeschreibung (res:1061).
    const GameData& gd = game_data(game_dir);
    const std::string desc = gd.texts.text_by_number(1061);
    const std::vector<TextLine> lines = tp.wrap(desc, f1, 1, 390);
    bool fits = !lines.empty();
    for (const TextLine& l : lines) fits = fits && l.width < 390;
    check(fits && lines.size() >= 3 && !lines.back().justify && lines.front().justify,
          "Beschreibung 1061 umbrochen in " + std::to_string(lines.size()) + " Zeilen unter 390 Pixeln");
    size_t colored = 0;
    for (const TextLine& l : lines)
        for (const TextWord& w : l.words) colored += w.color ? 1 : 0;
    check(colored >= 1, "Farbmarken färben Wörter (" + std::to_string(colored) + ")");
    size_t pos = 0;
    const std::string ae = "\xC3\xA4";
    check(next_codepoint(ae, pos) == 0xE4 && pos == 2, "UTF-8 ä");
}

SACRED_TEST_DATA(ui_scale_clicks) {
    fonts_registered(game_dir);
    const GameData& gd = game_data(game_dir);
    const int res[4][2] = {{1024, 768}, {1920, 1080}, {3840, 2160}, {2560, 1080}};
    for (const auto& rr : res) {
        const int w = rr[0], h = rr[1];
        const std::string tag = std::to_string(w) + "x" + std::to_string(h);
        const UiScale us = make_ui_scale(w, h);
        // Abbildung: virtuell -> Bildschirm -> virtuell.
        float vx = 0, vy = 0;
        const RectF p = us.place(RectF{512, 383, 0, 0});
        us.to_virtual(p.x, p.y, vx, vy);
        check(std::fabs(vx - 512) < 0.01f && std::fabs(vy - 383) < 0.01f, tag + ": Punkt hin und zurück");
        // Jeder Eintrag des Hauptmenüs, an seiner Mitte geklickt, löst seine eigene Wirkung aus.
        const Screen expect[7] = {Screen::Hero, Screen::Hero, Screen::Multiplayer, Screen::Options,
                                  Screen::Main,  Screen::Extras, Screen::Main};
        bool all = true;
        std::string detail;
        FontCache cache;
        FrontendData data;
        data.texts = &gd.texts;
        for (size_t k = 0; k < 7; ++k) {
            Frontend fe(Look::Sacred, cache, data);
            fe.take_events();
            const MenuEntry& e = fe.menu_entries(Screen::Main)[k];
            click_virtual(fe, w, h, Frontend::menu_entry_rect(e));
            const std::vector<FrontendEvent> ev = fe.take_events();
            bool ok = fe.screen() == expect[k];
            if (k == 6) ok = ok && has_event(ev, FrontendEvent::Kind::Quit);
            if (k == 4) ok = ok && !has_event(ev, FrontendEvent::Kind::Quit);  // gesperrt: nichts
            if (k == 1) ok = ok && fe.hero_underworld();
            all = all && ok;
            detail += ok ? "+" : "-";
        }
        check(all, tag + ": alle sieben Einträge treffen ihren Knopf " + detail);
        // Knapp neben dem Eintrag "Optionen" (links außerhalb der Trefferfläche) passiert nichts.
        {
            Frontend fe(Look::Sacred, cache, data);
            const RectF e = Frontend::menu_entry_rect(fe.menu_entries(Screen::Main)[3]);
            const RectF s = us.place(RectF{e.x - 4, e.y + e.h / 2, 0, 0});
            click(fe, w, h, s.x, s.y);
            check(fe.screen() == Screen::Main, tag + ": Klick neben den Eintrag wirkt nicht");
        }
        // Heldenwahl: Figurenfenster und Knöpfe.
        {
            Frontend fe(Look::Underworld, cache, data);
            fe.open_hero(true, true);
            click_virtual(fe, w, h, fe.figures()[3].window);  // Zwerg
            const bool chose = fe.hero_chosen() == 3 && fe.figures()[3].hero_class == 8;
            click_virtual(fe, w, h, Frontend::hero_start_rect());
            const std::vector<FrontendEvent> ev = fe.take_events();
            bool started = false;
            for (const FrontendEvent& e : ev)
                if (e.kind == FrontendEvent::Kind::StartGame && e.hero_class == 8) started = true;
            check(chose && started && fe.screen() == Screen::Loading,
                  tag + ": Zwerg gewählt, Spiel starten führt in den Ladebildschirm");
        }
    }
    // Oberflächengröße begrenzt: in 4K mit Höchstfaktor 1 sitzt das Menü klein in der Mitte und trifft trotzdem.
    {
        FontCache cache;
        FrontendData data;
        Frontend fe(Look::Sacred, cache, data);
        UiSettings s;
        s.ui_scale = 1;
        fe.set_settings(s);
        const UiScale us = fe.ui_scale(3840, 2160);
        check(std::fabs(us.scale - 1) < 1e-4f && std::fabs(us.off_x - 1408) < 0.5f, "Höchstfaktor 1 in 4K: mittig, 1:1");
        click_virtual(fe, 3840, 2160, Frontend::menu_entry_rect(fe.menu_entries(Screen::Main)[3]));
        check(fe.screen() == Screen::Options, "4K mit Höchstfaktor 1: Optionen getroffen");
    }
}

SACRED_TEST_DATA(ui_menu_flow) {
    fonts_registered(game_dir);
    const GameData& gd = game_data(game_dir);
    FontCache cache;
    FrontendData data;
    data.texts = &gd.texts;
    data.heroes = &gd.heroes;
    const int W = 1024, H = 768;
    Frontend fe(Look::Sacred, cache, data);
    std::vector<FrontendEvent> ev = fe.take_events();
    bool music = false;
    for (const FrontendEvent& e : ev) music = music || (e.kind == FrontendEvent::Kind::PlayMusic && e.name == "MUSIC_MENU");
    check(music && fe.screen() == Screen::Main, "Start im Hauptmenü mit Menümusik");
    {
        Frontend uw(Look::Underworld, cache, data);
        const std::vector<FrontendEvent> e = uw.take_events();
        check(!e.empty() && e[0].name == "MENU_ADDON", "Unterwelt-Ansicht spielt MENU_ADDON");
    }
    // Texte der Einträge sind belegt.
    bool texts = true;
    for (Screen s : {Screen::Main, Screen::Multiplayer, Screen::Extras})
        for (const MenuEntry& e : fe.menu_entries(s)) texts = texts && fe.text(e.key) != e.key;
    check(texts, "alle Menüeinträge haben einen Text in global.res");

    // Tastatur: Pfeil ab wählt den ersten Eintrag, Eingabe öffnet die Heldenwahl.
    {
        UiInput in;
        in.key_down = true;
        fe.frame(nullptr, W, H, in);
        key(fe, false, true);
        check(fe.screen() == Screen::Hero && !fe.hero_underworld() && fe.figures().size() == 6,
              "Pfeil ab + Eingabe: Heldenwahl des ersten Spiels mit sechs Figuren");
        key(fe, true);
        check(fe.screen() == Screen::Main, "Esc in der Heldenwahl: zurück");
    }
    // Optionen: Haken VSync, Auflösung aus der Klappliste, OK schreibt.
    click_virtual(fe, W, H, Frontend::menu_entry_rect(fe.menu_entries(Screen::Main)[3]));
    check(fe.screen() == Screen::Options, "Optionen geöffnet");
    const bool vs = fe.options_edit().vsync;
    click_virtual(fe, W, H, Frontend::options_vsync_tick());
    check(fe.options_edit().vsync != vs, "Haken VSync schaltet um");
    click_virtual(fe, W, H, Frontend::options_resolution_bar());  // öffnet die Liste
    // Zeile 7 der Liste (2560x1080): Grundlinie bar.y + 46 + 22 * 7.
    const RectF bar = Frontend::options_resolution_bar();
    click_virtual(fe, W, H, RectF{bar.x, bar.y + 46 + 22 * 7 - 12, bar.w, 4});
    check(fe.options_edit().width == 2560 && fe.options_edit().height == 1080, "Klappliste wählt 2560x1080 (" +
          std::to_string(fe.options_edit().width) + "x" + std::to_string(fe.options_edit().height) + ")");
    click_virtual(fe, W, H, Frontend::options_ok_rect());
    ev = fe.take_events();
    bool applied = false;
    for (const FrontendEvent& e : ev)
        if (e.kind == FrontendEvent::Kind::ApplySettings && e.settings.width == 2560 && e.settings.vsync != vs)
            applied = true;
    check(applied && fe.screen() == Screen::Main && fe.settings().width == 2560, "OK übernimmt und meldet die Einstellungen");
    // Abbrechen verwirft.
    click_virtual(fe, W, H, Frontend::menu_entry_rect(fe.menu_entries(Screen::Main)[3]));
    click_virtual(fe, W, H, Frontend::options_vsync_tick());
    click_virtual(fe, W, H, Frontend::options_cancel_rect());
    ev = fe.take_events();
    check(fe.screen() == Screen::Main && !has_event(ev, FrontendEvent::Kind::ApplySettings) &&
              fe.settings().vsync != vs,
          "Abbrechen verwirft die Änderung");
    // Extras -> Abspann -> Esc -> Extras -> Zurück.
    click_virtual(fe, W, H, Frontend::menu_entry_rect(fe.menu_entries(Screen::Main)[5]));
    check(fe.screen() == Screen::Extras, "Extras geöffnet");
    click_virtual(fe, W, H, Frontend::menu_entry_rect(fe.menu_entries(Screen::Extras)[1]));
    check(fe.screen() == Screen::Extras, "Intro gesperrt (Paket video)");
    click_virtual(fe, W, H, Frontend::menu_entry_rect(fe.menu_entries(Screen::Extras)[0]));
    check(fe.screen() == Screen::Credits, "Abspann geöffnet");
    key(fe, true);
    check(fe.screen() == Screen::Extras, "Esc im Abspann: zurück zu den Extras");
    click_virtual(fe, W, H, Frontend::menu_entry_rect(fe.menu_entries(Screen::Extras)[3]));
    check(fe.screen() == Screen::Main, "Zurück aus den Extras");
    // Heldenwahl: Wahl, Start gesperrt ohne Wahl, Zurück.
    click_virtual(fe, W, H, Frontend::menu_entry_rect(fe.menu_entries(Screen::Main)[0]));
    click_virtual(fe, W, H, Frontend::hero_start_rect());
    check(fe.screen() == Screen::Hero, "Spiel starten ohne Wahl gesperrt");
    click_virtual(fe, W, H, fe.figures()[1].window);
    check(fe.hero_chosen() == 1 && fe.figures()[1].hero_class == 1, "Klick auf die zweite Figur wählt die Seraphim");
    click_virtual(fe, W, H, Frontend::hero_back_rect());
    check(fe.screen() == Screen::Main, "Zurück aus der Heldenwahl");
    // Esc im Hauptmenü fragt; Abbrechen schließt, OK beendet.
    key(fe, true);
    check(fe.quit_dialog_open(), "Esc im Hauptmenü öffnet die Abfrage");
    click_virtual(fe, W, H, Frontend::quit_cancel_rect());
    check(!fe.quit_dialog_open() && fe.screen() == Screen::Main, "Abbrechen schließt die Abfrage");
    key(fe, true);
    fe.take_events();
    click_virtual(fe, W, H, Frontend::quit_ok_rect());
    check(has_event(fe.take_events(), FrontendEvent::Kind::Quit), "OK in der Abfrage beendet");
    // Abspann aus credits2.txt.
    {
        FrontendData d2 = data;
        const std::vector<uint8_t> c = read_file(path_join(game_dir, "credits2.txt"));
        d2.credits.assign(c.begin(), c.end());
        Frontend fc(Look::Sacred, cache, d2);
        fc.open(Screen::Credits);
        UiInput in;
        in.dt = 0.1;
        for (int i = 0; i < 3000 && fc.screen() == Screen::Credits; ++i) fc.frame(nullptr, W, H, in);
        check(fc.screen() == Screen::Extras, "Abspann endet von selbst in den Extras");
    }
}

SACRED_TEST(ui_settings_file) {
    UiSettings s;
    s.width = 2560;
    s.height = 1080;
    s.mode = WindowMode::Borderless;
    s.vsync = false;
    s.ui_scale = 1.5f;
    s.ui_integer = true;
    s.music_volume = 35;
    s.renderer = "gdi";
    const UiSettings back = parse_settings(format_settings(s));
    check(back == s, "Einstellungen: schreiben und lesen ergibt dasselbe");
    const UiSettings junk = parse_settings("# x\nresolution = 12x9\nwindow = fliegend\nvsync = 2\nui_scale = auto\n"
                                           "music_volume = 101\nunbekannt = 1\nresolution=800x600\n");
    check(junk.width == 800 && junk.height == 600 && junk.mode == WindowMode::Windowed && junk.vsync &&
              junk.ui_scale == 0 && junk.music_volume == 80,
          "kaputte Werte und unbekannte Schlüssel werden übergangen");
    const std::string path = path_join(exe_directory(), "test_ui_settings.ini");
    check(save_settings(path, s), "Einstellungsdatei geschrieben");
    UiSettings loaded;
    check(load_settings(path, &loaded) && loaded == s, "Einstellungsdatei gelesen");
    std::remove(path.c_str());
    UiSettings untouched;
    check(!load_settings(path, &untouched) && untouched == UiSettings(), "fehlende Datei: Vorgaben bleiben");
}

SACRED_TEST(ui_water) {
    MenuWater w;
    // Projektion wie OpenSacred menus.md: Mitte des Hauptmenü-Gitters auf Zeile 619, ferner Rand auf 499.
    float sx = 0, sy = 0;
    w.project(0, 0, 0, &sx, &sy);
    check(std::fabs(sy - 619) < 1 && std::fabs(sx - 512) < 0.01f, "Gittermitte auf Zeile " + num(sy));
    check(std::fabs(w.row_screen_y(0, 32) - 499) < 1, "ferner Rand auf Zeile " + num(w.row_screen_y(0, 32)));
    check(!w.moving(0, 0) && w.moving(32, 32) && w.moving(57, 32) && !w.moving(57, 10), "Scheibe der bewegten Punkte");
    w.drop(32, 32);
    float before = 0;
    for (int i = 0; i < 10; ++i) w.step();
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) before = (std::max)(before, std::fabs(w.height(r, c)));
    bool still_zero = true, finite = true;
    for (int i = 0; i < 300; ++i) w.step();
    float after = 0;
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) {
            after = (std::max)(after, std::fabs(w.height(r, c)));
            finite = finite && std::isfinite(w.height(r, c));
            if (!w.moving(r, c)) still_zero = still_zero && w.height(r, c) == 0;
        }
    check(before > 0 && finite && still_zero, "Tropfen breitet sich aus, Rand bleibt still");
    check(after < before, "Wellen klingen ab, größte Höhe (" + num(before) + " -> " + num(after) + ")");
    MenuWater t;
    int drops = 0;
    for (int i = 0; i < 300; ++i) drops += t.update(0.1);  // 30 s
    check(drops >= 8 && drops <= 21, "Tropfen alle 1,5 bis 4 s: " + std::to_string(drops) + " in 30 s");
}

SACRED_TEST_DATA(ui_figures) {
    // Füße des Gladiators (-100, -82,5, -59) fallen auf (101, 663) (OpenSacred equipment.md).
    float sx = 0, sy = 0;
    FigureCamera::project(Vec3{-100, -82.5f, -59}, &sx, &sy);
    check(std::fabs(sx - 101) < 1 && std::fabs(sy - 663) < 1, "Gladiator-Füße auf (" + num(sx) + ", " + num(sy) + ")");
    const Vec3 back = FigureCamera::unproject(sx, sy, -82.5f);
    check(std::fabs(back.x + 100) < 0.05f && std::fabs(back.z + 59) < 0.05f, "Umkehrung der Projektion");
    const std::vector<FigureDef> gold = figures_gold(), first = figures_sacred();
    check(gold.size() == 8 && first.size() == 6, "acht und sechs Figuren");
    const uint32_t order[8] = {2, 1, 9, 8, 5, 3, 4, 6};
    bool ok = true;
    for (size_t k = 0; k < 8; ++k) {
        ok = ok && gold[k].hero_class == order[k] && class_description_number(gold[k].hero_class) >= 1060 &&
             class_intro_sound(gold[k].hero_class) != 0;
        FigureCamera::project(gold[k].position, &sx, &sy);
        // Füße liegen im unteren Teil ihres Fensters oder knapp darunter.
        ok = ok && sx > gold[k].window.x - 20 && sx < gold[k].window.x + gold[k].window.w + 20;
    }
    check(ok, "Tabelle 0x9E3248: Reihenfolge der Klassen, Füße unter ihren Fenstern");
    FigureCamera::project(first[0].position, &sx, &sy);
    check(std::fabs(sx - 130) < 0.5f && std::fabs(sy - 566) < 0.5f, "erstes Spiel: Füße auf dem Felsen");
    const GameData& gd = game_data(game_dir);
    bool texts = true, models = true;
    for (const FigureDef& d : gold) {
        texts = texts && gd.texts.contains(sacred_hash_number(class_description_number(d.hero_class))) &&
                gd.texts.contains(sacred_hash(class_default_name_key(d.hero_class)));
        models = models && !gd.items[d.hero_class].name().empty();
    }
    check(texts, "Beschreibung und Vorgabename jeder Klasse in global.res");
    check(models, "Items.pak nennt das Modell jeder Klasse");
    bool tmpl = true;
    for (const FigureDef& d : gold) {
        bool found = false;
        for (const HeroTemplate& h : gd.heroes) found = found || h.summary.hero_class == d.hero_class;
        tmpl = tmpl && found;
    }
    check(tmpl, "jede Klasse hat ihre Heldenvorlage");
}

SACRED_TEST_DATA(ui_background_tiles) {
    TextureArchive tex(path_join(game_dir, "PAK/texture.pak"));
    bool all = true;
    for (int b = 0; b < kBgCount; ++b)
        for (const std::string& n : background_tiles(b)) {
            const int i = tex.find(n);
            all = all && i >= 0 && tex.info(uint32_t(i)).width == 256 && tex.info(uint32_t(i)).height == 256;
        }
    check(all, "alle 72 Kacheln der sechs Hintergründe vorhanden, je 256x256");
    // GUI_OPTION1..12 gibt es in der GOG 2.28 (Sätze 332 bis 343, Format 6), anders als OpenSacred menus.md sagt.
    const int o1 = tex.find("GUI_OPTION1.TGA");
    check(o1 == 332 && tex.info(332).format == kTexArgb8888, "GUI_OPTION1.TGA ist Satz 332, Format 6");
    const int t12 = tex.find("GUI_UW_OPTION12.TGA");
    const Image raw = tex.decode(uint32_t(t12));
    int faint = 0;
    for (uint32_t p : raw.pixels) faint += ((p >> 24) >= 195 && (p >> 24) < 255) ? 1 : 0;
    const Image bg = assemble_background(tex, kBgMainUw);
    int fixed = 0;
    for (int y = 512; y < 768; ++y)
        for (int x = 768; x < 1024; ++x) fixed += (bg.at(x, y) >> 24) == 255 ? 1 : 0;
    check(t12 == 347 && faint > 30000 && fixed > 39000,
          "GUI_UW_OPTION12 (Satz 347) durchscheinend (" + std::to_string(faint) + "), nach der Korrektur deckend (" +
              std::to_string(fixed) + ")");
}

// Ganzzahliger UI-Maßstab rundet auf den nächsten Faktor, solange höchstens rund 10 % über den Bildschirm ragen.
SACRED_TEST(ui_integer_scale_rounding) {
    check(make_ui_scale(2560, 1440, 1024, 768, true, 0).scale == 2.0f, "2560x1440 ganzzahlig: Faktor 2 (1,875 gerundet)");
    check(make_ui_scale(2518, 1416, 1024, 768, true, 0).scale == 2.0f, "2518x1416 ganzzahlig: Faktor 2 (1,84 gerundet)");
    check(std::fabs(make_ui_scale(1920, 1080, 1024, 768, true, 0).scale - 1.40625f) < 1e-4f,
          "1920x1080 ganzzahlig: 1,41 bleibt, weil Faktor 1 das Bild um 29 % verkleinern würde");
    check(std::fabs(make_ui_scale(1600, 1200, 1024, 768, true, 0).scale - 1.5625f) < 1e-4f,
          "1600x1200 ganzzahlig: 2 ragt 28 % über, 1 verkleinert um 36 %: 1,56 bleibt");
    check(make_ui_scale(1280, 960, 1024, 768, true, 0).scale == 1.0f, "1280x960 ganzzahlig: Faktor 1 (1,25, nur 20 % kleiner)");
    check(make_ui_scale(3840, 2160, 1024, 768, true, 0).scale == 3.0f, "3840x2160 ganzzahlig: Faktor 3 (2,81 gerundet)");
    check(std::fabs(make_ui_scale(2560, 1440, 1024, 768, false, 0).scale - 1.875f) < 1e-4f, "ohne ganzzahlig: 1,875");
}

// Heldenname: Tippen, Rücktaste (UTF-8-bewusst), Entf, Höchstlänge 15.
SACRED_TEST_DATA(ui_hero_name_edit) {
    fonts_registered(game_dir);
    const GameData& gd = game_data(game_dir);
    FontCache cache;
    FrontendData data;
    data.texts = &gd.texts;
    data.heroes = &gd.heroes;
    Frontend fe(Look::Sacred, cache, data);
    UiInput in;
    in.typed = "Ann\xc3\xa4";  // "Annä"
    fe.edit_hero_name(in);
    check(fe.hero_name() == "Ann\xc3\xa4", "getippter Text mit Umlaut landet im Namen");
    UiInput bs;
    bs.key_backspace = true;
    fe.edit_hero_name(bs);
    check(fe.hero_name() == "Ann", "Rücktaste löscht den letzten Buchstaben (zwei UTF-8-Bytes)");
    UiInput lng;
    lng.typed = "abcdefghijklmnopqrstuvwxyz";
    fe.edit_hero_name(lng);
    check(fe.hero_name().size() == 15, "höchstens 15 Zeichen: " + fe.hero_name());
    UiInput del;
    del.key_delete = true;
    fe.edit_hero_name(del);
    check(fe.hero_name().empty(), "Entf leert das Feld");
}
