// Oberfläche (engine/ui, Meilenstein 10): Ladebilder, Schriften rastern und messen, Abbildung der virtuellen
// 1024x768 auf beliebige Auflösungen (dieselben Klickpunkte treffen dieselben Knöpfe), Menüablauf ohne
// Fenster, Einstellungsdatei, Wasser der Menüs, Kamera der Heldenwahl, Hintergrundkacheln.
// Spieltexte stehen nicht im Quelltext (nur Kennungen und Längen).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <string>
#include <vector>

#include "assets/pe_resource.h"
#include "assets/texture.h"
#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "core/image_file.h"
#include "gamedata/gamedata.h"
#include "gfx/soft_renderer.h"
#include "oracle_path.h"
#include "ui/bmp.h"
#include "ui/font.h"
#include "ui/frontend.h"
#include "ui/frontend_assets.h"
#include "ui/hero_figures.h"
#include "ui/loading_bar.h"
#include "ui/menu_fx.h"
#include "ui/menu_water.h"
#include "ui/settings.h"
#include "ui/text.h"
#include "ui/ui.h"
#include "ui/widgets.h"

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

SACRED_TEST(ui_glyph_like_original) {
    // Sacred.exe 0x64BAE0: Weiß 15, Schwarz 0, sonst abgeschnittener Mittelwert der 4-Bit-Kanäle, mindestens 1 bei
    // Summe > 1.
    check(glyph_alpha4(0xffffffu) == 15 && glyph_alpha4(0) == 0, "Weiß 15, Schwarz 0");
    check(glyph_alpha4(0x808080u) == 8 && glyph_alpha4(0x101000u) == 1 && glyph_alpha4(0x100000u) == 0,
          "Mittelwert, Untergrenze 1 erst ab Summe 2");
    // Eine volle Spalte in der Mitte einer 3 x 3-Glyphe (Zelle 5 x 5 mit Rand): das Original zeigt sie breiter
    // und an den Kanten halb gedeckt (lineare Filterung, Abtastung an der Pixelecke).
    std::vector<uint8_t> cell(25, 0);
    for (int y = 1; y <= 3; ++y) cell[size_t(y) * 5 + 2] = 15;
    const Image gimg = original_glyph(cell, 3, 3);
    int covered = 0;
    for (int x = 0; x < gimg.width; ++x) covered += (gimg.at(x, 2) >> 24) > 0 ? 1 : 0;
    check(gimg.width == 4 && gimg.height == 4, "Quad gw+1 x gh+1");
    check(covered >= 2, "eine Spalte Tinte deckt mindestens zwei Pixel (" + std::to_string(covered) + ")");
}

SACRED_TEST(ui_menu_fx) {
    // Sacred.exe 0x754900: Verschiebung der Muster und Lage der Textur in Bildschirmkoordinaten (x / 512).
    double du, dv;
    menu_fx_shift_base(0, &du, &dv);
    check(du == 0 && dv == 0, "t = 0: keine Verschiebung");
    menu_fx_shift_glow(100, &du, &dv);
    check(std::fabs(du - std::sin(3.3)) < 1e-12 && std::fabs(dv - std::sin(5.8)) < 1e-12,
          "Schimmer: sin(0,033 t), sin(0,058 t)");
    Image tex(4, 4, 0xff000000u);
    tex.at(1, 2) = 0xffff8040u;
    check(sample_wrap(tex, 1.375, 2.625) == 0xffff8040u, "Texelmitte trifft genau, Wiederholung über 1 hinaus");
    check(sample_wrap(tex, -0.625, -0.375) == 0xffff8040u, "Wiederholung auch unter 0");
    const uint32_t mid = sample_wrap(tex, 0.5, 0.625);  // halb zwischen Texel 1 und 2 der Zeile 2
    check(((mid >> 16) & 0xff) == 128, "bilinear: halbe Strecke gibt halbe Farbe");
    Image mask(2, 1, 0x00ffffffu);
    mask.at(1, 0) = 0x80ffffffu;
    UiScale us;
    const Image layer = menu_fx_layer(mask, 0, 0, us, tex, 0, 0);
    check(layer.at(0, 0) == 0 && (layer.at(1, 0) >> 24) == 0x80,
          "Alpha kommt aus der Maske, ungedeckte Pixel bleiben leer");
}

// Zeile Gewaltdarstellung wie 0x81A180: nur mit VIOLENCE in der Settings.cfg und nicht 2.
// Every combination of the switches: -ini always wins, else any unattended switch keeps the file out.
SACRED_TEST(ui_settings_file_used) {
    for (int mask = 0; mask < 128; ++mask) {
        const auto bit = [mask](int i) { return (mask & (1 << i)) != 0; };
        RunSwitches run;
        run.autopilot = bit(0);
        run.shot = bit(1);
        run.quit = bit(2);
        run.background = bit(3);
        run.script = bit(4);
        run.script_input = bit(5);
        run.ini_given = bit(6);
        const bool unattended = bit(0) || bit(1) || bit(2) || bit(3) || (bit(4) && !bit(5));
        check(settings_file_used(run) == (bit(6) || !unattended), "switches " + std::to_string(mask));
    }
}

SACRED_TEST(ui_violence_row) {
    check(original_shows_violence("SOUND : 1\r\nVIOLENCE : 0\r\n"), "0: die Zeile steht da");
    check(original_shows_violence("VIOLENCE : 1"), "1: auch");
    check(!original_shows_violence("VIOLENCE : 2"), "2 nimmt sie weg");
    check(!original_shows_violence("SOUND : 1\nNOVIOLENCE : 0\n"), "ohne Schlüssel fehlt sie");
    check(original_compat_video("SOUND : 1\r\nCOMPAT_VIDEO : 1\r\n") && original_compat_video("COMPAT_VIDEO : 0"),
          "COMPAT_VIDEO with any value");
    check(!original_compat_video("SOUND : 1\n") && !original_compat_video("COMPAT_VIDEO : \r\nSOUND : 1\r\n"),
          "without the line or without a value");
}

SACRED_TEST(ui_loading_bar_fill) {
    // Sacred.exe 0x6468B9: 23 - ftol(Prozent * -7.67f), Prozent auf 0 bis 100 begrenzt.
    check(loading_bar_fill(0) == 23 && loading_bar_fill(-5) == 23, "0 %: nur das linke Zierstück (23 Pixel)");
    check(loading_bar_fill(100) == 790 && loading_bar_fill(250) == 790, "100 %: bis vor das rechte Zierstück (790)");
    check(loading_bar_fill(30) == 253 && loading_bar_fill(50) == 406 && loading_bar_fill(60) == 483,
          "Schritte des Programmstarts 30, 50, 60 %");
    check(loading_bar_fill(0.0001f) == 23 && loading_bar_fill(0.5f) == 26, "kleine Werte schneiden ab");
    Image full(kLoadingBarW, kLoadingBarH, 0xffff0000u), empty(kLoadingBarW, kLoadingBarH, 0xff0000ffu);
    const Image bar = compose_loading_bar(full, empty, 30, "");
    check(bar.width == 813 && bar.height == 35 && bar.at(252, 10) == 0xffff0000u && bar.at(253, 10) == 0xff0000ffu,
          "links gefüllt bis Spalte 252, ab 253 leer");
    const Image text = compose_loading_bar(full, empty, 30, "TypeManager");
    int light = 0;
    for (uint32_t p : text.pixels)
        if (((p >> 8) & 0xff) > 0xb0 && (p & 0xff) > 0x60) ++light;  // Textfarbe R 248, G 232, B 165
    check(light > 30, "Schrittname in heller Farbe gezeichnet (" + std::to_string(light) + " Pixel)");
}

SACRED_TEST_DATA(ui_loading_bar_exe) {
    // Belegt an der GOG-Exe 2.28: RT_BITMAP 112 (leer) und 113 (rot) sind 813 x 35, 24 Bit.
    const std::vector<uint8_t> exe = read_file(path_join(game_dir, "Sacred.exe"));
    const ByteView v(exe.data(), exe.size());
    for (uint32_t id : {112u, 113u}) {
        const std::vector<uint8_t> f = pe_bitmap_file(v, id);
        check(!f.empty(), "RT_BITMAP " + std::to_string(id) + " vorhanden");
        const Image img = decode_bmp(ByteView(f.data(), f.size()));
        check(img.width == 813 && img.height == 35, "RT_BITMAP " + std::to_string(id) + " ist 813 x 35");
    }
    check(pe_bitmap_file(v, 9999).empty(), "fehlende Ressource gibt leer");
    bool threw = false;
    try {
        const uint8_t junk[64] = {'X'};
        pe_resource(ByteView(junk, sizeof(junk)), 2, 112);
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "keine PE-Datei wirft");
}

// S1 (docs/plan.md): Ladebild des Programmstarts beim Schritt "TypeManager" gegen das Orakel (Original 2.28, nativer
// Lauf, docs/slice.md, Bild p01-start-036: zehn Pixel Füllung, 0,033). Der Schritt "Ready" bei voller Füllung kommt im
// nativen Lauf zwischen zwei Aufnahmen im Sekundenabstand und ist nicht aufgenommen. Orakel-Ordner siehe
// tests/oracle_path.h. Ausgenommen ist nur der Schriftzug im Balken.
SACRED_TEST_DATA(ui_startup_loading_vs_oracle) {
    const std::string oracle = test::native_oracle_path(game_dir, "slice1a/p01-start-036.png", __func__);
    if (oracle.empty()) return;
    const Image want = load_image_file(oracle);
    fonts_registered(game_dir);
    const GameData& gd = game_data(game_dir);
    Vfs vfs(game_dir, "");
    TextureArchive tex(path_join(game_dir, "PAK/texture.pak"));
    SoftRenderer soft(1024, 768);
    FrontendAssets assets(vfs, soft, tex);
    FontCache cache;
    FrontendData data;
    data.texts = &gd.texts;
    data.heroes = &gd.heroes;
    Frontend fe(Look::Underworld, cache, data);
    fe.set_assets(&assets);
    fe.open(Screen::Loading);
    fe.set_loading_progress(0.033f);
    fe.set_loading_step("TypeManager");
    Image got;
    soft.begin_frame(0xff000000u);
    fe.frame(&soft, 1024, 768, UiInput());
    soft.end_frame(&got);
    check(got.width == want.width && got.height == want.height, "beide 1024 x 768");
    int bad = 0, text_bad = 0;
    for (int y = 0; y < 768; ++y)
        for (int x = 0; x < 1024; ++x) {
            const uint32_t a = got.at(x, y), b = want.at(x, y);
            int d = 0;
            for (int k = 0; k < 24; k += 8) d = (std::max)(d, std::abs(int((a >> k) & 0xff) - int((b >> k) & 0xff)));
            if (d <= 24) continue;
            if (x >= 412 && x < 612 && y >= 700 && y < 735)
                ++text_bad;  // Schriftzug "Ready", mittig im Balken
            else
                ++bad;
        }
    check(bad == 0, "außerhalb des Schriftzugs gleich dem Orakel (" + std::to_string(bad) +
                        " Pixel weichen ab, im "
                        "Schriftzug " +
                        std::to_string(text_bad) + ")");
}

SACRED_TEST_DATA(ui_newgame_loading_vs_oracle) {
    // Ladebild beim neuen Spiel gegen das Orakel (slice1a p05-laden-004: Schritt "Scripts", Füllung 755 Pixel).
    const std::string oracle = test::native_oracle_path(game_dir, "slice1a/p05-laden-004.png", __func__);
    if (oracle.empty()) return;
    const Image want = load_image_file(oracle);
    fonts_registered(game_dir);
    const GameData& gd = game_data(game_dir);
    Vfs vfs(game_dir, "");
    TextureArchive tex(path_join(game_dir, "PAK/texture.pak"));
    SoftRenderer soft(1024, 768);
    FrontendAssets assets(vfs, soft, tex);
    FontCache cache;
    FrontendData data;
    data.texts = &gd.texts;
    data.heroes = &gd.heroes;
    Frontend fe(Look::Underworld, cache, data);
    fe.set_assets(&assets);
    fe.open(Screen::Loading);
    fe.set_loading_progress(0.955f);
    fe.set_loading_step("Scripts");
    Image got;
    soft.begin_frame(0xff000000u);
    fe.frame(&soft, 1024, 768, UiInput());
    soft.end_frame(&got);
    int bad = 0, text_bad = 0;
    for (int y = 0; y < 768; ++y)
        for (int x = 0; x < 1024; ++x) {
            const uint32_t a = got.at(x, y), b = want.at(x, y);
            int d = 0;
            for (int k = 0; k < 24; k += 8) d = (std::max)(d, std::abs(int((a >> k) & 0xff) - int((b >> k) & 0xff)));
            if (d <= 24) continue;
            if (x >= 412 && x < 612 && y >= 700 && y < 735)
                ++text_bad;  // Schriftzug im Balken
            else
                ++bad;
        }
    check(bad == 0, "Ladebild des neuen Spiels außerhalb des Schriftzugs gleich dem Orakel (" + std::to_string(bad) +
                        " Pixel weichen ab, im Schriftzug " + std::to_string(text_bad) + ")");
}

SACRED_TEST_DATA(ui_hero_frame_vs_oracle) {
    // Rahmen der Tafel der Heldenwahl gegen das Orakel (slice1a p04, Seraphim gewählt, 1024 x 768): die Stücke
    // der Randstreifen liegen auf den Pixeln des Originals (Wasser dahinter bewegt sich, daher Anteil statt 0).
    const std::string oracle = test::oracle_path(game_dir, "slice1a/p04-seraphim.png");
    check(file_exists(oracle), "Orakel-Bild vorhanden: " + oracle);
    if (!file_exists(oracle)) return;
    const Image want = load_image_file(oracle);
    fonts_registered(game_dir);
    const GameData& gd = game_data(game_dir);
    Vfs vfs(game_dir, "");
    TextureArchive tex(path_join(game_dir, "PAK/texture.pak"));
    SoftRenderer soft(1024, 768);
    FrontendAssets assets(vfs, soft, tex);
    FontCache cache;
    FrontendData data;
    data.texts = &gd.texts;
    data.heroes = &gd.heroes;
    Frontend fe(Look::Underworld, cache, data);
    fe.set_original_mode(true);
    fe.set_assets(&assets);
    fe.open_hero(true, true);
    fe.choose_hero(1);
    Image got;
    for (int i = 0; i < 3; ++i) {
        UiInput in;
        in.dt = 0.02;
        soft.begin_frame(0xff000000u);
        fe.frame(&soft, 1024, 768, in);
        soft.end_frame(&got);
    }
    struct Strip {
        const char* name;
        int x0, y0, x1, y1;
    };
    // Die Randstreifen mit den gespiegelten Stücken (rechts, unten) und ihre Gegenseiten.
    const Strip strips[] = {{"links", 283, 560, 300, 720},
                            {"rechts", 725, 560, 742, 720},
                            {"oben", 300, 538, 720, 556},
                            {"unten", 300, 725, 720, 750}};
    // Das Software-Gerät des nativen Laufs wählt bei den gespiegelten Stücken andere Texel als die Engine: ein Pixel
    // Versatz ist die Ursache (docs/slice.md, "What the hidden desktop needs"), deshalb gilt der beste Versatz.
    for (const Strip& s : strips) {
        int best = 100, total = 0;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                int bad = 0;
                total = 0;
                for (int y = s.y0; y < s.y1; ++y)
                    for (int x = s.x0; x < s.x1; ++x) {
                        ++total;
                        bad += sacred::test::channel_gap(got.at(x - dx, y - dy), want.at(x, y)) > 40 ? 1 : 0;
                    }
                best = (std::min)(best, bad * 100 / total);
            }
        check(best < 10,
              std::string("Rahmen ") + s.name + ": höchstens 10 % Pixel weichen ab (" + std::to_string(best) + " %)");
    }
}

namespace {

struct InkBox {
    int x0 = 9999, x1 = -1;
    int baseline = -1;  // unterste Zeile mit mindestens zwei Fünfteln der Tinte der vollsten Zeile (ohne Unterlängen)
};

// Lage der hellen Schrift in einem Bereich: Rot und Grün über min_rg, Blau mindestens min_b (weiß, gelb oder gold).
InkBox ink_box(const Image& img, const RectI& r, int min_rg, int min_b) {
    InkBox b;
    std::vector<int> rows(size_t(r.h), 0);
    for (int y = r.y; y < r.y + r.h; ++y)
        for (int x = r.x; x < r.x + r.w; ++x) {
            const uint32_t p = img.at(x, y);
            if (int((p >> 16) & 255) <= min_rg || int((p >> 8) & 255) <= min_rg || int(p & 255) < min_b) continue;
            b.x0 = (std::min)(b.x0, x);
            b.x1 = (std::max)(b.x1, x);
            ++rows[size_t(y - r.y)];
        }
    const int most = *std::max_element(rows.begin(), rows.end());
    for (int k = 0; k < r.h; ++k)
        if (most > 0 && rows[size_t(k)] * 5 >= most * 2) b.baseline = r.y + k;
    return b;
}

enum class Edge { Left, Right, Center };

struct Word {
    const char* name;
    RectI area;
    Edge edge;  // die Kante, an der das Wort ausgerichtet ist
};

// Die ausgerichtete Kante höchstens tol_x, die Grundlinie höchstens 1 Pixel neben dem Orakel. Die Breiten und
// Höhen selbst weichen um 1 bis 2 Pixel ab (Wine rastert AntiquaSSK anders als GDI).
void check_words(const Image& got, const Image& want, const std::vector<Word>& words, int min_rg, int min_b,
                 int tol_x = 1) {
#ifdef _WIN32
    const int tol_y = 1;
#else
    // stb_truetype rastert ohne das Hinting von GDI: Wörter sitzen bis zu 4 Pixel anders (docs/macos.md).
    tol_x += 3;
    const int tol_y = 4;
#endif
    for (const Word& w : words) {
        const InkBox a = ink_box(got, w.area, min_rg, min_b), b = ink_box(want, w.area, min_rg, min_b);
        const int dx = w.edge == Edge::Left    ? a.x0 - b.x0
                       : w.edge == Edge::Right ? a.x1 - b.x1
                                               : (a.x0 + a.x1 - b.x0 - b.x1) / 2;
        check(a.x1 >= 0 && b.x1 >= 0 && std::abs(dx) <= tol_x && std::abs(a.baseline - b.baseline) <= tol_y,
              std::string(w.name) + " wie im Orakel (Versatz " + std::to_string(dx) + ", " +
                  std::to_string(a.baseline - b.baseline) + ")");
    }
}

// Ein Menübildschirm im Original-Modus bei 1024 x 768, ohne Maus.
Image render_screen(const std::string& game_dir, Screen screen) {
    fonts_registered(game_dir);
    const GameData& gd = game_data(game_dir);
    Vfs vfs(game_dir, "");
    TextureArchive tex(path_join(game_dir, "PAK/texture.pak"));
    SoftRenderer soft(1024, 768);
    FrontendAssets assets(vfs, soft, tex);
    FontCache cache;
    FrontendData data;
    data.texts = &gd.texts;
    data.heroes = &gd.heroes;
    Frontend fe(Look::Underworld, cache, data);
    fe.set_original_mode(true);
    fe.set_assets(&assets);
    // Die Vorgaben der Engine, nur die Tonqualität wie im Orakel (2D, ohne 3D-Karte).
    UiSettings st;
    st.opt.sound_quality = 1;
    fe.set_settings(st);
    if (screen == Screen::Saves)
        fe.open_saves(false);
    else
        fe.open(screen);
    Image got;
    for (int i = 0; i < 3; ++i) {
        UiInput in;
        in.dt = 1.0;  // die Zeilen der Menüs blenden ein
        soft.begin_frame(0xff000000u);
        fe.frame(&soft, 1024, 768, in);
        soft.end_frame(&got);
    }
    return got;
}

bool oracle_menu(const std::string& game_dir, const char* name, Image* out) {
    const std::string path = test::oracle_path(game_dir, std::string("menus/") + name);
    check(file_exists(path), "Orakel-Bild vorhanden: " + path);
    if (!file_exists(path)) return false;
    *out = load_image_file(path);
    return true;
}

// Anteil der Pixel eines Bereichs in Prozent, die in einem Kanal um mehr als 24 abweichen.
int percent_off(const Image& got, const Image& want, const RectI& r) {
    int bad = 0;
    for (int y = r.y; y < r.y + r.h; ++y)
        for (int x = r.x; x < r.x + r.w; ++x) {
            const uint32_t a = got.at(x, y), b = want.at(x, y);
            int d = 0;
            for (int k = 0; k < 24; k += 8) d = (std::max)(d, std::abs(int((a >> k) & 0xff) - int((b >> k) & 0xff)));
            bad += d > 24 ? 1 : 0;
        }
    return bad * 100 / (r.w * r.h);
}

// Like percent_off with the best shift of the engine picture by up to one pixel: the software device of the native
// runs rounds a one pixel seam of the window frames to the neighbouring pixel (docs/slice.md).
int percent_off_shifted(const Image& got, const Image& want, const RectI& r) {
    int best = 100;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            int bad = 0;
            for (int y = r.y; y < r.y + r.h; ++y)
                for (int x = r.x; x < r.x + r.w; ++x)
                    bad += sacred::test::channel_gap(got.at(x - dx, y - dy), want.at(x, y)) > 24 ? 1 : 0;
            best = (std::min)(best, bad * 100 / (r.w * r.h));
        }
    return best;
}

}  // namespace

SACRED_TEST_DATA(ui_options_vs_oracle) {
    // Optionsfenster gegen das Orakel (menus/m08, Karte 3482): Titel, Beschriftungen, Knöpfe, Fugen der Rahmen und
    // die Vorgaben der Haken und Regler.
    Image want;
    if (!oracle_menu(game_dir, "m08-optionen.png", &want)) return;
    const Image got = render_screen(game_dir, Screen::Options);
    const auto c = Edge::Center;
    const auto l = Edge::Left;
    const auto r = Edge::Right;
    check_words(got, want,
                {{"Titel Grafik", {170, 28, 164, 32}, c},
                 {"Titel Lautstärke", {650, 28, 164, 32}, c},
                 {"Titel Einsammeln", {170, 252, 164, 32}, c},
                 {"Titel Tonoptionen", {650, 252, 164, 32}, c},
                 {"Titel Sonstiges", {170, 476, 164, 32}, c},
                 {"Titel Mehrspieler", {650, 476, 164, 32}, c}},
                190, 190, 2);
    check_words(got, want,
                {{"Low", {270, 62, 140, 30}, r},
                 {"Medium", {270, 99, 140, 30}, r},
                 {"High", {270, 136, 140, 30}, r},
                 {"Graphic Details", {60, 118, 170, 30}, l},
                 {"Map Transparency", {60, 170, 198, 28}, l},
                 {"SPEECH", {500, 118, 144, 30}, r},
                 {"Atmospheric Animation", {76, 280, 324, 28}, l},
                 {"Collect", {76, 370, 124, 30}, l},
                 {"Everything", {240, 336, 170, 30}, r},
                 {"Sound Quality", {556, 370, 149, 30}, l},
                 {"2D - All effects", {705, 373, 185, 29}, r},
                 {"Follow opponents", {76, 513, 324, 29}, l},
                 {"Fog of War", {76, 587, 324, 29}, l},
                 {"FSAA", {76, 661, 324, 29}, l},
                 {"Data flow", {556, 537, 100, 29}, l},
                 {"MODEM", {660, 555, 230, 28}, r},
                 {"Cancel", {605, 648, 100, 30}, c},
                 {"OK", {805, 648, 95, 30}, c}},
                190, 190);
    // Fugen zwischen Leisten und Eckstücken: die Spalte x1 und die Zeile y1 der Kästen (Grafik 448 und 192). In Spalte
    // 448 zählen die durchlaufenden Linien der Leiste (Zeilen 39, 43, 213), sonst rundet das Orakel anders (ui.cpp).
    const struct {
        const char* name;
        RectI r;
    } seams[] = {{"Spalte 448, Zeile 39", {448, 39, 1, 1}},   {"Spalte 448, Zeile 43", {448, 43, 1, 1}},
                 {"Spalte 448, Zeile 213", {448, 213, 1, 1}}, {"Spalte 928 oben", {928, 32, 1, 12}},
                 {"Zeile 192 rechts", {464, 192, 9, 1}},      {"Zeile 192 links", {32, 192, 9, 1}}};
    for (const auto& s : seams) {
        const int off = percent_off_shifted(got, want, s.r);
        check(off <= 15, std::string("keine Fuge, ") + s.name + " (" + std::to_string(off) + " % weichen ab)");
    }
    // Haken, Auswahlknöpfe und Regler: Stellung wie im Orakel (Vorgaben Folgen, Autosave, Musik).
    const struct {
        const char* name;
        RectI r;
    } controls[] = {{"Haken Folgen", {416, 507, 35, 36}},
                    {"Haken Autosave", {416, 544, 35, 36}},
                    {"Regler SFX", {688, 64, 200, 32}},
                    {"Regler Musik", {688, 160, 200, 32}}};
    for (const auto& s : controls) {
        const int off = percent_off(got, want, s.r);
        check(off <= 8, std::string(s.name) + " wie im Orakel (" + std::to_string(off) + " % weichen ab)");
    }
}

SACRED_TEST_DATA(ui_submenus_vs_oracle) {
    // Zeilen der Untermenüs Extras und Mehrspieler (menus/m02, m04): goldene Schrift im dunklen Rund.
    Image want;
    if (oracle_menu(game_dir, "m02-extras.png", &want))
        check_words(render_screen(game_dir, Screen::Extras), want,
                    {{"Credits", {390, 270, 250, 34}, Edge::Center},
                     {"Intro", {390, 304, 250, 32}, Edge::Center},
                     {"Underworld Intro", {390, 336, 250, 32}, Edge::Center},
                     {"Extras Back", {440, 398, 140, 36}, Edge::Center}},
                    100, 0, 2);
    if (oracle_menu(game_dir, "m04-multiplayer.png", &want))
        check_words(render_screen(game_dir, Screen::MpMenu), want,
                    {{"Local Network", {390, 302, 250, 34}, Edge::Center},
                     {"Closed Internet", {390, 336, 250, 32}, Edge::Center},
                     {"Open Internet", {390, 368, 250, 32}, Edge::Center},
                     {"Mehrspieler Back", {440, 430, 140, 36}, Edge::Center}},
                    100, 0, 2);
}

SACRED_TEST_DATA(ui_load_empty_vs_oracle) {
    // Laden ohne Spielstände (menus/m07): beide Titel und drei Zeilen mit je dreimal <empty>.
    Image want;
    if (!oracle_menu(game_dir, "m07-load-leer.png", &want)) return;
    const Image got = render_screen(game_dir, Screen::Saves);
    check_words(
        got, want,
        {{"Titel Quicksave", {80, 28, 104, 32}, Edge::Center}, {"Titel Savegames", {80, 284, 104, 32}, Edge::Center}},
        190, 190);
    std::vector<Word> rows;
    const int tops[9] = {312, 346, 380, 447, 481, 515, 583, 617, 651};
    for (int y : tops) rows.push_back({"<empty>", {250, y, 120, 28}, Edge::Left});
    check_words(got, want, rows, 190, 60);
    // Die vier Ecken der gewählten Zeile (48, 304) 672 x 112, ungefiltert verkleinert wie im Orakel (am Bild gesehen,
    // in der Exe nicht gelesen); seitenverkehrt wären es 46 bis 49 %.
    for (const RectI& r :
         {RectI{48, 304, 32, 32}, RectI{688, 304, 32, 32}, RectI{48, 384, 32, 32}, RectI{688, 384, 32, 32}}) {
        const int off = percent_off(got, want, r);
        check(off <= 30, "Auswahlecke bei " + std::to_string(r.x) + ", " + std::to_string(r.y) + " wie im Orakel (" +
                             std::to_string(off) + " % weichen ab)");
    }
}

SACRED_TEST_DATA(ui_bmp_loading) {
    // OpenSacred docs/02 §11: 1024x768, 24 Bit, Zeilen von unten.
    const char* files[] = {"PAK/loading0.bmp",    "PAK/loading1.bmp", "PAK/LoadingUW00.bmp",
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
    b[18] = 2;  // Breite 2
    b[22] = 0xff;
    b[23] = 0xff;
    b[24] = 0xff;
    b[25] = 0xff;  // Höhe -1
    b[26] = 1;
    b[28] = 16;
    b[54] = 0x00;
    b[55] = 0x7c;  // rot voll
    b[56] = 0x1f;
    b[57] = 0x00;  // blau voll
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
    check(placeholders == 32,
          "FONT_TTF01..32 sind 32 einfarbige Platzhalter (0xFCCC): " + std::to_string(placeholders));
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
    check(ant.line_height() == 20,
          "AntiquaSSK 17 Pixel: tmHeight 20 wie das Original (" + std::to_string(ant.line_height()) + ")");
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
    TextStyle literal = f1;
    literal.literal = true;
    check(tp.width("<empty>", f1, 1) == 0 && tp.width("<empty>", literal, 1) > tp.width("empty", literal, 1) + 8,
          "literal: spitze Klammern sind Text");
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
        const Screen expect[7] = {Screen::Hero,  Screen::Hero,   Screen::MpMenu, Screen::Options,
                                  Screen::Saves, Screen::Extras, Screen::Main};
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
        check(std::fabs(us.scale - 1) < 1e-4f && std::fabs(us.off_x - 1408) < 0.5f,
              "Höchstfaktor 1 in 4K: mittig, 1:1");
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
    for (const FrontendEvent& e : ev)
        music = music || (e.kind == FrontendEvent::Kind::PlayMusic && e.name == "MUSIC_MENU");
    check(music && fe.screen() == Screen::Main, "Start im Hauptmenü mit Menümusik");
    {
        Frontend uw(Look::Underworld, cache, data);
        const std::vector<FrontendEvent> e = uw.take_events();
        check(!e.empty() && e[0].name == "MENU_ADDON", "Unterwelt-Ansicht spielt MENU_ADDON");
    }
    // Texte der Einträge sind belegt.
    bool texts = true;
    for (Screen s : {Screen::Main, Screen::MpMenu, Screen::Extras})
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
    click_virtual(fe, W, H, Frontend::options_display_rect());  // eigene Seite "Anzeige"
    check(fe.options_display_page(), "Optionen: Seite Anzeige geöffnet");
    const bool vs = fe.options_edit().vsync;
    click_virtual(fe, W, H, Frontend::options_vsync_tick());
    check(fe.options_edit().vsync != vs, "Haken VSync schaltet um");
    click_virtual(fe, W, H, Frontend::options_resolution_bar());  // öffnet die Liste
    // Zeile 7 der Liste (2560x1080): Grundlinie bar.y + 46 + 22 * 7.
    const RectF bar = Frontend::options_resolution_bar();
    click_virtual(fe, W, H, RectF{bar.x, bar.y + 46 + 22 * 7 - 12, bar.w, 4});
    check(fe.options_edit().width == 2560 && fe.options_edit().height == 1080,
          "Klappliste wählt 2560x1080 (" + std::to_string(fe.options_edit().width) + "x" +
              std::to_string(fe.options_edit().height) + ")");
    click_virtual(fe, W, H, Frontend::options_ok_rect());
    ev = fe.take_events();
    bool applied = false;
    for (const FrontendEvent& e : ev)
        if (e.kind == FrontendEvent::Kind::ApplySettings && e.settings.width == 2560 && e.settings.vsync != vs)
            applied = true;
    check(applied && fe.screen() == Screen::Main && fe.settings().width == 2560,
          "OK übernimmt und meldet die Einstellungen");
    // Abbrechen verwirft.
    click_virtual(fe, W, H, Frontend::menu_entry_rect(fe.menu_entries(Screen::Main)[3]));
    click_virtual(fe, W, H, Frontend::options_display_rect());
    click_virtual(fe, W, H, Frontend::options_vsync_tick());
    click_virtual(fe, W, H, Frontend::options_cancel_rect());
    ev = fe.take_events();
    check(
        fe.screen() == Screen::Main && !has_event(ev, FrontendEvent::Kind::ApplySettings) && fe.settings().vsync != vs,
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
    s.cheats = true;
    s.renderer = "gdi";
    const UiSettings back = parse_settings(format_settings(s));
    check(back == s, "Einstellungen: schreiben und lesen ergibt dasselbe");
    const std::string release_019 =
        "resolution = 1920x1080\nwindow = exclusive\nvsync = yes\nskip_intro = true\ncheats = 1\n";
    const std::string shared_keys =
        "width = 1920\nheight = 1080\nwindow = fullscreen\nvsync = 1\nskip_intro = 1\ncheats = 1\n";
    check(parse_settings(release_019) == parse_settings(shared_keys),
          "release 0.19.0 keys and shared launcher keys load the same settings");
    const std::string migrated = format_settings(parse_settings(release_019), release_019);
    check(migrated.find("resolution =") == std::string::npos && migrated.find("width = 1920\n") != std::string::npos &&
              migrated.find("height = 1080\n") != std::string::npos &&
              migrated.find("window = fullscreen\n") != std::string::npos,
          "saving release 0.19.0 settings migrates to shared keys");
    const std::string duplicated_size =
        format_settings(parse_settings("resolution = 1600x900\nresolution = 1920x1080\n"),
                        "resolution = 1600x900\nresolution = 1920x1080\n");
    check(duplicated_size.find("resolution =") == std::string::npos &&
              duplicated_size.find("width = 1920\n") != std::string::npos,
          "duplicate old size keys migrate using the last value");
    const UiSettings junk = parse_settings(
        "# x\nresolution = 12x9\nwindow = fliegend\nvsync = 2\nui_scale = auto\n"
        "music_volume = 101\nunbekannt = 1\nresolution=800x600\n");
    check(junk.width == 800 && junk.height == 600 && junk.mode == WindowMode::Windowed && junk.vsync &&
              junk.ui_scale == 0 && junk.music_volume == 51,
          "kaputte Werte und unbekannte Schlüssel werden übergangen");
    const std::string path = path_join(re::executable_dir(), "test_ui_settings.ini");
    check(save_settings(path, s), "Einstellungsdatei geschrieben");
    UiSettings loaded;
    check(load_settings(path, &loaded) && loaded == s, "Einstellungsdatei gelesen");
    // A save changes values only: comments, the unknown key, the [section] line and the order stay. Of two equal keys
    // the last one counts and gets the new value.
    re::write_file(path, "# mine\nvsync = 1\nfuture_key = 7\n[video]\nmusic_volume = 90\nvsync = 0   # twice\n");
    UiSettings hand;
    check(load_settings(path, &hand) && !hand.vsync && hand.music_volume == 90, "file written by hand");
    hand.vsync = true;
    hand.music_volume = 20;
    std::string text;
    check(save_settings(path, hand) && re::read_file(path, &text), "saved over the file written by hand");
    check(text.rfind("# mine\nvsync = 1\nfuture_key = 7\n[video]\nmusic_volume = 20\nvsync = 1   # twice\n", 0) == 0,
          "what the engine does not know stays: " + text.substr(0, 120));
    UiSettings again;
    check(load_settings(path, &again) && again == hand, "and the new values are read");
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
    // Schauausrüstung: jeder Item-Typ der Tabelle hat in Items.pak ein Modell (Tabelle 0x9E3248 +0x04).
    bool gear = true;
    size_t counted = 0;
    for (const FigureDef& d : gold)
        for (uint32_t t : d.items)
            if (t) {
                ++counted;
                gear = gear && t < gd.items.size() && !gd.items[t].name().empty();
            }
    check(gear && counted == 29,
          "Schauausrüstung: 29 Item-Typen der Tabelle, jeder mit Modellnamen (" + std::to_string(counted) + ")");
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
    check(all, "alle 84 Kacheln der sieben Hintergründe vorhanden, je 256x256");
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
    check(t12 == 347 && faint > 30000 && fixed > 39000, "GUI_UW_OPTION12 (Satz 347) durchscheinend (" +
                                                            std::to_string(faint) + "), nach der Korrektur deckend (" +
                                                            std::to_string(fixed) + ")");
}

// Ganzzahliger UI-Maßstab rundet auf den nächsten Faktor, solange höchstens rund 10 % über den Bildschirm ragen.
SACRED_TEST(ui_integer_scale_rounding) {
    check(make_ui_scale(2560, 1440, 1024, 768, true, 0).scale == 2.0f,
          "2560x1440 ganzzahlig: Faktor 2 (1,875 gerundet)");
    check(make_ui_scale(2518, 1416, 1024, 768, true, 0).scale == 2.0f,
          "2518x1416 ganzzahlig: Faktor 2 (1,84 gerundet)");
    check(std::fabs(make_ui_scale(1920, 1080, 1024, 768, true, 0).scale - 1.40625f) < 1e-4f,
          "1920x1080 ganzzahlig: 1,41 bleibt, weil Faktor 1 das Bild um 29 % verkleinern würde");
    check(std::fabs(make_ui_scale(1600, 1200, 1024, 768, true, 0).scale - 1.5625f) < 1e-4f,
          "1600x1200 ganzzahlig: 2 ragt 28 % über, 1 verkleinert um 36 %: 1,56 bleibt");
    check(make_ui_scale(1280, 960, 1024, 768, true, 0).scale == 1.0f,
          "1280x960 ganzzahlig: Faktor 1 (1,25, nur 20 % kleiner)");
    check(make_ui_scale(3840, 2160, 1024, 768, true, 0).scale == 3.0f,
          "3840x2160 ganzzahlig: Faktor 3 (2,81 gerundet)");
    check(std::fabs(make_ui_scale(2560, 1440, 1024, 768, false, 0).scale - 1.875f) < 1e-4f, "ohne ganzzahlig: 1,875");
}

// Heldenname: Tippen, Rücktaste (UTF-8-bewusst), Entf, Höchstlänge 63 wie das Original.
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
    lng.typed = std::string(75, 'x');
    fe.edit_hero_name(lng);
    check(fe.hero_name().size() == 63, "höchstens 63 Zeichen: " + fe.hero_name());
    UiInput del;
    del.key_delete = true;
    fe.edit_hero_name(del);
    check(fe.hero_name().empty(), "Entf leert das Feld");
}

SACRED_TEST(ui_options_sound_preview) {
    FontCache cache;
    Frontend fe(Look::Underworld, cache, FrontendData());
    fe.open(Screen::Options);
    const UiSettings saved = fe.settings();
    auto preview = [&](const RectF& rect) {
        fe.take_events();
        click_virtual(fe, 1024, 768, rect);
        const auto events = fe.take_events();
        check(!has_event(events, FrontendEvent::Kind::ApplySettings), "preview does not save");
        for (const auto& e : events)
            if (e.kind == FrontendEvent::Kind::PreviewSound) return e.settings;
        check(false, "expected live sound settings");
        return UiSettings();
    };
    check(preview({690, 64, 10, 32}).opt.sfx_volume == 0, "effects preview");
    check(preview({690, 112, 10, 32}).opt.voice_volume == 0, "voice preview");
    check(preview({690, 160, 10, 32}).music_volume == 0, "music preview");
    check(!preview({896, 276, 35, 36}).opt.sound, "mute preview");
    const UiSettings restored = preview(Frontend::options_cancel_rect());
    check(restored.opt == saved.opt && restored.music_volume == saved.music_volume && fe.settings() == saved,
          "cancel restores the saved mix");
}

SACRED_TEST(ui_options_game_settings) {
    // Optionsfenster des Originals: die Werte überstehen sacred.ini, Fremdwerte außerhalb der Grenzen werden
    // übergangen.
    UiSettings a;
    a.opt.detail_level = 0;
    a.opt.map_alpha = 200;
    a.opt.sfx_volume = 125;
    a.opt.pickup_auto = 2;
    a.opt.net_speed = 1;
    const UiSettings b = parse_settings(format_settings(a));
    check(b.opt == a.opt, "Werte des Optionsfensters überstehen die Datei");
    const UiSettings c = parse_settings("detail_level = 7\nmap_alpha = 255\nnet_speed = 0\n");
    check(c.opt == GameOptions(), "Werte außerhalb der Grenzen bleiben bei der Vorgabe");
    // Intro-Filme überspringen: Vorgabe an, wird gespeichert, Fremdwert wird übergangen.
    check(UiSettings().skip_intro, "Intro-Filme überspringen: Vorgabe an");
    UiSettings off;
    off.skip_intro = false;
    check(!parse_settings(format_settings(off)).skip_intro, "skip_intro = 0 übersteht die Datei");
    check(parse_settings("skip_intro = 2\n").skip_intro, "skip_intro mit Fremdwert bleibt bei der Vorgabe");
    // Teleportersteine auf der Weltkarte wählen (#3748): Vorgabe aus (Liste wie im Original), übersteht die Datei.
    UiSettings stones;
    stones.waypoint_map = true;
    check(!UiSettings().waypoint_map && parse_settings(format_settings(stones)).waypoint_map &&
              !parse_settings("waypoint_map = 7\n").waypoint_map,
          "waypoint_map: Vorgabe aus, übersteht die Datei, Fremdwert wird übergangen");
    UiSettings orig;
    orig.original_mode = true;
    check(!UiSettings().original_mode && parse_settings(format_settings(orig)).original_mode,
          "original_mode: Vorgabe aus, übersteht die Datei");
    // Regler: Knauf bei x + 52 + trunc(f * (w - 107) - 15) (Exe 0x75300D), Trefferfläche "-" 37 breit.
    FontCache cache;
    FrontendData data;
    Frontend fe(Look::Underworld, cache, data);
    click_virtual(fe, 1024, 768, Frontend::menu_entry_rect(fe.menu_entries(Screen::Main)[3]));
    check(fe.screen() == Screen::Options && !fe.options_display_page(), "Optionen öffnen auf der Seite des Originals");
    const int before = fe.options_edit().opt.detail_level;
    click_virtual(fe, 1024, 768, RectF{416, before == 0 ? 130.0f : 56.0f, 35, 36});
    check(fe.options_edit().opt.detail_level != before, "Auswahlknopf der Detailstufe wählt");
    click_virtual(fe, 1024, 768, Frontend::options_ok_rect());
    check(fe.settings().opt.detail_level != before, "OK übernimmt die Detailstufe");
}

SACRED_TEST(ui_saves_window) {
    // Fenster der Spielstände (Karte 3481): immer drei Zeilen, Namensfeld wie 0x71E1AA, Platzhalter nie im Namen.
    // Ohne global.res ist der Platzhalter die Kennung selbst.
    const std::string empty = "UI_SAVE_EMPTY";
    FontCache cache;
    FrontendData data;
    Frontend fe(Look::Underworld, cache, data);
    auto frame = [&](const std::string& typed) {
        UiInput in;
        in.dt = 0.02;
        in.typed = typed;
        fe.frame(nullptr, 1024, 768, in);
    };
    auto press = [&](const RectF& r) { click_virtual(fe, 1024, 768, r); };
    auto saved = [&](std::string* name, uint32_t* slot) {
        for (const FrontendEvent& e : fe.take_events())
            if (e.kind == FrontendEvent::Kind::SaveGame) {
                *name = e.name;
                *slot = e.id;
                return true;
            }
        return false;
    };
    auto stand = [](int slot, const char* name) {
        SaveInfo s;
        s.slot = slot;
        s.name = name;
        return s;
    };
    std::string name;
    uint32_t slot = 0;

    fe.open_saves(true);
    frame("");
    check(fe.save_name_field(1).empty() && fe.save_name_field(2) == empty && fe.save_name_field(3) == empty,
          "leere Liste: gewähltes Feld leer, die anderen mit Platzhalter");
    frame("Chapel");
    press(Frontend::saves_save_rect());
    check(saved(&name, &slot) && name == "Chapel" && slot == uint32_t(-1) && fe.screen() == Screen::Main,
          "Getipptes wird in den ersten freien Platz gespeichert");

    fe.open_saves(true);
    fe.set_saves({stand(1, "Alt")});
    frame("");
    check(fe.save_name_field(1) == "Chapel", "beim nächsten Öffnen steht das Getippte noch im Feld");

    press(Frontend::saves_group_rect(2));
    check(fe.save_name_field(2) == empty && fe.save_name_field(1) == "Alt",
          "Druck auf die leere Zeile holt den Platzhalter, die verlassene zeigt wieder ihren Namen");
    frame("x");
    press(Frontend::saves_save_rect());
    check(saved(&name, &slot) && name == "x", "der Platzhalter gehört nicht zum Namen (" + name + ")");

    fe.open_saves(true);
    frame("");
    press(Frontend::saves_group_rect(3));
    press(Frontend::saves_save_rect());
    check(saved(&name, &slot) && name.empty(), "dritte Zeile wählbar, ohne Tippen bleibt der Name leer");

    fe.new_game_session();
    fe.open_saves(true);
    frame("");
    check(fe.save_name_field(1).empty(), "neue Sitzung: Feld leer, auch über einem Spielstand");
    press(Frontend::saves_group_rect(1));
    check(fe.save_name_field(1) == "Alt", "Druck in die Zeile holt ihren Namen");
    key(fe, false, true);
    check(fe.quit_dialog_open(), "Enter über unverändertem Namen fragt das Laden");
    press(Frontend::quit_ok_rect());
    check(has_event(fe.take_events(), FrontendEvent::Kind::LoadGame), "OK der Abfrage lädt");

    // Rollen: im Spiel höchstens Länge - 2 (am Ende eine leere Zeile).
    fe.open_saves(true);
    fe.set_saves({stand(1, "A"), stand(2, "B"), stand(3, "C")});
    frame("");
    press(RectF{720, 635, 28, 36});
    press(RectF{720, 635, 28, 36});
    check(fe.save_name_field(1) == "B" && fe.save_name_field(2) == "C" && fe.save_name_field(3) == empty,
          "gerollt bis zur leeren Zeile am Ende");

    fe.open_saves(false);
    fe.set_saves({});
    frame("");
    press(RectF{820, 288, 92, 32});
    check(!fe.quit_dialog_open(), "Laden aus dem Menü ohne Spielstand tut nichts");
}

// Texte in Knöpfen und Reitern (Karte #4012): was nicht in die Breite passt, wird schmaler gesetzt, nie breiter als
// die Fläche und nie unter 60 % der Größe; was passt, bleibt, wie es ist. Lange deutsche Wörter als Probe.
SACRED_TEST(ui_text_fit) {
    FontCache fonts;
    Ui ui(fonts);
    ui.begin(nullptr, make_ui_scale(2560, 1440), UiInput());
    const TextStyle st = style_font1();
    const std::string longest = "Kampfkünste und Kombinationen";
    const float natural = ui.text_width(longest, st);
    check(natural > 100, "die Schrift misst (" + std::to_string(natural) + ")");
    const float room = natural * 0.8f;
    const TextStyle fit = ui.fitted(longest, st, room);
    check(ui.text_width(longest, fit) <= room + 0.5f, "passt in 80 % der natürlichen Breite");
    check(fit.size < st.size && fit.size >= st.size * 0.6f - 0.01f, "Schrift kleiner, nicht unter 60 %");
    check(ui.fitted("Ja", st, 200).size == st.size && ui.fitted("Ja", st, 200).letter_spacing == st.letter_spacing,
          "kurzer Text bleibt unverändert");
    const TextStyle tight = ui.fitted(longest, st, 10);
    check(tight.size >= st.size * 0.6f - 0.01f, "bei zu wenig Platz bleibt es bei 60 %");
}
