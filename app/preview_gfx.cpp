// Prüfansicht Renderer (Meilenstein 3/14): "sacred.exe -preview gfx [-renderer d3d9|gdi] [-fullscreen]
// [-exclusive] [-vsync 0|1] [-first <textur>]".
// Welt in voller Auflösung: Gelände aus texturierten Rauten, zwei sich durchdringende drehende Flächen und
// ein Fächer aus Dreiecken mit Z-Puffer, Alpha- und additive Mischung. Oberfläche in virtuellen 1024x768
// (UiScale): Leiste unten mit Texturen aus texture.pak als Sprites, beschnittener Laufstreifen, Karte oben
// rechts, Anzeige von Renderer, Auflösung und Bildern pro Sekunde.
// Tasten: Alt+Enter Fenster/Vollbild, F2 nächste Auflösung, F3 VSync an/aus, Esc beendet.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "core/image.h"
#include "core/log.h"
#include "display.h"
#include "gfx/renderer.h"
#include "gfx/viewport.h"
#include "platform/clock.h"
#include "platform/window.h"
#include "preview.h"

namespace sacred {
namespace {

constexpr float kPi = 3.14159265f;

struct Res {
    int w, h;
};
const Res kResolutions[] = {{1280, 720}, {1920, 1080}, {2560, 1080}, {2560, 1440}, {3840, 2160}, {1024, 768}};

// Kleine Pixelschrift 3x5 für die Anzeige (Bit 2 = linke Spalte), nur die Zeichen, die gebraucht werden.
struct Glyph {
    char c;
    uint8_t rows[5];
};
const Glyph kFont[] = {
    {'0', {7, 5, 5, 5, 7}}, {'1', {2, 6, 2, 2, 7}}, {'2', {7, 1, 7, 4, 7}}, {'3', {7, 1, 7, 1, 7}},
    {'4', {5, 5, 7, 1, 1}}, {'5', {7, 4, 7, 1, 7}}, {'6', {7, 4, 7, 5, 7}}, {'7', {7, 1, 1, 1, 1}},
    {'8', {7, 5, 7, 5, 7}}, {'9', {7, 5, 7, 1, 7}}, {'x', {0, 5, 2, 5, 0}}, {'D', {6, 5, 5, 5, 6}},
    {'G', {7, 4, 5, 5, 7}}, {'I', {7, 2, 2, 2, 7}}, {'F', {7, 4, 6, 4, 4}}, {'P', {7, 5, 7, 4, 4}},
    {'S', {7, 4, 7, 1, 7}}, {'V', {5, 5, 5, 5, 2}}, {'/', {1, 1, 2, 4, 4}}, {'.', {0, 0, 0, 0, 2}},
    {'-', {0, 0, 7, 0, 0}}, {'B', {6, 5, 6, 5, 6}}, {'W', {5, 5, 5, 7, 5}}, {'E', {7, 4, 6, 4, 7}},
    {'L', {4, 4, 4, 4, 7}}, {'R', {6, 5, 6, 5, 5}}, {'N', {7, 5, 5, 5, 5}}, {'O', {7, 5, 5, 5, 7}},
    {'Y', {5, 5, 2, 2, 2}}, {'C', {7, 4, 4, 4, 7}},
};

void draw_text(Renderer& r, const std::string& s, float x, float y, float px, uint32_t color) {
    for (char c : s) {
        for (const Glyph& g : kFont) {
            if (g.c != c) continue;
            for (int row = 0; row < 5; ++row)
                for (int col = 0; col < 3; ++col)
                    if (g.rows[row] & (4 >> col))
                        r.fill_rect(RectF{x + float(col) * px, y + float(row) * px, px, px}, color, BlendMode::Alpha);
        }
        x += 4 * px;
    }
}

// Weicher Lichtfleck für die additive Mischung: weiß, Alpha fällt zum Rand ab.
Image make_glow(int size) {
    Image img(size, size);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            const float dx = (float(x) + 0.5f) / float(size) * 2 - 1, dy = (float(y) + 0.5f) / float(size) * 2 - 1;
            const float d = std::sqrt(dx * dx + dy * dy);
            const float a = d >= 1 ? 0 : (1 - d) * (1 - d);
            img.at(x, y) = (uint32_t(std::lround(a * 255.0f)) << 24) | 0xffffffu;
        }
    return img;
}

struct Scene {
    std::vector<TextureId> sprites;
    TextureId ground = 0;
    TextureId wall = 0;
    TextureId glow = 0;
};

// Gelände: Rautengitter in Schrägansicht (wie Sacred), hinten fern (Z groß), vorn nah.
void draw_ground(Renderer& r, const Scene& sc, float t) {
    const float W = float(r.width()), H = float(r.height());
    const float unit = H / 720.0f;
    const float cw = 64 * unit, ch = 32 * unit;
    const int n = 14;
    const float cx = W * 0.5f, cy = H * 0.5f - float(n) * ch * 0.5f;
    const float scroll = std::fmod(t * 0.25f, 1.0f);
    std::vector<Vertex> v;
    v.reserve(size_t(n) * n * 6);
    for (int gy = 0; gy < n; ++gy)
        for (int gx = 0; gx < n; ++gx) {
            const float fx = float(gx) - scroll, fy = float(gy) - scroll;
            auto corner = [&](float ax, float ay, float u, float vv) {
                Vertex p;
                p.x = cx + (ax - ay) * cw * 0.5f;
                p.y = cy + (ax + ay) * ch * 0.5f;
                p.z = 0.99f - (ax + ay) / float(4 * n);
                p.u = u;
                p.v = vv;
                const int shade = 150 + int(105.0f * (ax + ay) / float(2 * n));
                const uint32_t s = uint32_t(shade > 255 ? 255 : shade);
                p.color = 0xff000000u | (s << 16) | (s << 8) | s;
                return p;
            };
            const Vertex a = corner(fx, fy, 0, 0), b = corner(fx + 1, fy, 1, 0), c = corner(fx + 1, fy + 1, 1, 1),
                         d = corner(fx, fy + 1, 0, 1);
            v.push_back(a);
            v.push_back(b);
            v.push_back(c);
            v.push_back(a);
            v.push_back(c);
            v.push_back(d);
        }
    r.draw_triangles(sc.ground, v.data(), int(v.size()), BlendMode::Opaque, DepthMode::TestWrite);
}

// Zwei senkrecht stehende Flächen, die sich um die Hochachse drehen und einander durchdringen: zeigt den
// Z-Puffer (Schnittlinie wandert). Orthografisch, Tiefe aus der Drehung.
void draw_spinning_walls(Renderer& r, const Scene& sc, float t, float cx, float cy) {
    const float unit = float(r.height()) / 720.0f;
    const float s = 120 * unit;
    for (int k = 0; k < 2; ++k) {
        const float ang = t * 0.8f + float(k) * kPi * 0.5f;
        const float ca = std::cos(ang), sa = std::sin(ang);
        Vertex q[4];
        const float us[4] = {-1, 1, 1, -1}, vs[4] = {-1, -1, 1, 1};
        for (int i = 0; i < 4; ++i) {
            q[i].x = cx + us[i] * ca * s;
            q[i].y = cy + vs[i] * s * 0.9f - us[i] * sa * s * 0.25f;
            q[i].z = 0.5f + us[i] * sa * 0.2f;
            q[i].u = (us[i] + 1) * 0.5f;
            q[i].v = (vs[i] + 1) * 0.5f;
            q[i].color = k ? 0xffffd0a0u : 0xffa0d0ffu;
        }
        const Vertex tri[6] = {q[0], q[1], q[2], q[0], q[2], q[3]};
        r.draw_triangles(k ? sc.wall : sc.sprites[sc.sprites.size() > 1 ? 1 : 0], tri, 6, BlendMode::Opaque,
                         DepthMode::TestWrite);
    }
}

// Fächer aus gedrehten Dreiecken mit Farbverlauf an den Ecken, abwechselnd vor und hinter einer
// halbdurchsichtigen Scheibe (Alpha, DepthMode::Test).
void draw_fan(Renderer& r, const Scene& sc, float t, float cx, float cy) {
    const float unit = float(r.height()) / 720.0f;
    const float rad = 110 * unit;
    std::vector<Vertex> v;
    const int n = 7;
    for (int i = 0; i < n; ++i) {
        const float a0 = -t * 1.3f + float(i) * 2 * kPi / float(n), a1 = a0 + 0.55f;
        const float z = (i & 1) ? 0.3f : 0.7f;
        Vertex c, p, q;
        c.x = cx;
        c.y = cy;
        c.z = z;
        c.u = 0.5f;
        c.v = 0.5f;
        c.color = 0xffffffffu;
        p.x = cx + std::cos(a0) * rad;
        p.y = cy + std::sin(a0) * rad;
        p.z = z;
        p.u = 0;
        p.v = 1;
        p.color = 0xffff4040u;
        q.x = cx + std::cos(a1) * rad;
        q.y = cy + std::sin(a1) * rad;
        q.z = z;
        q.u = 1;
        q.v = 1;
        q.color = 0xff40ff40u;
        v.push_back(c);
        v.push_back(p);
        v.push_back(q);
    }
    r.draw_triangles(sc.sprites[sc.sprites.size() > 5 ? 5 : 0], v.data(), int(v.size()), BlendMode::Opaque,
                     DepthMode::TestWrite);
    // Scheibe bei Z 0,5: die Dreiecke mit Z 0,3 liegen davor, die mit 0,7 dahinter.
    Vertex d[6];
    const float s = rad * 0.8f;
    const float xs[4] = {cx - s, cx + s, cx + s, cx - s}, ys[4] = {cy - s, cy - s, cy + s, cy + s};
    Vertex qd[4];
    for (int i = 0; i < 4; ++i) {
        qd[i].x = xs[i];
        qd[i].y = ys[i];
        qd[i].z = 0.5f;
        qd[i].color = 0xa0203060u;
    }
    d[0] = qd[0];
    d[1] = qd[1];
    d[2] = qd[2];
    d[3] = qd[0];
    d[4] = qd[2];
    d[5] = qd[3];
    r.draw_triangles(0, d, 6, BlendMode::Alpha, DepthMode::Test);
}

void draw_effects(Renderer& r, const Scene& sc, float t) {
    const float W = float(r.width()), H = float(r.height());
    const float unit = H / 720.0f;
    // Additive Lichter auf einer Kreisbahn.
    const uint32_t tint[5] = {0xffff8020u, 0xff20a0ffu, 0xffffff40u, 0xffff40ffu, 0xff40ff80u};
    for (int i = 0; i < 5; ++i) {
        const float a = t * 0.7f + float(i) * 2 * kPi / 5;
        const float x = W * 0.5f + std::cos(a) * W * 0.3f, y = H * 0.55f + std::sin(a) * H * 0.18f;
        const float s = 180 * unit;
        r.draw_sprite(sc.glow, RectI{0, 0, 64, 64}, RectF{x - s * 0.5f, y - s * 0.5f, s, s}, tint[i],
                      BlendMode::Additive);
    }
    // Halbdurchsichtige Sprites (Alpha 50 Prozent) überlappend.
    for (int i = 0; i < 3 && i * 3 < int(sc.sprites.size()); ++i) {
        const TextureId id = sc.sprites[size_t(i) * 3];  // die Bildnisse
        int tw = 0, th = 0;
        r.texture_size(id, tw, th);
        const float s = 140 * unit;
        const float x = W * 0.12f + float(i) * s * 0.55f, y = H * 0.22f + float(i) * s * 0.3f;
        r.draw_sprite(id, RectI{0, 0, tw, th}, RectF{x, y, s, s}, 0x80ffffffu, BlendMode::Alpha);
    }
}

void draw_ui(Renderer& r, const Scene& sc, float t, const std::string& status) {
    const UiScale ui = make_ui_scale(r.width(), r.height());
    // Leiste unten mittig (verankert am unteren Rand).
    const RectF bar = ui.place(RectF{112, 672, 800, 96}, Anchor::Bottom);
    r.fill_rect(bar, 0xc0181410u);
    r.fill_rect(RectF{bar.x, bar.y, bar.w, 2 * ui.scale}, 0xffc8a050u);
    const int slots = 8;
    for (int i = 0; i < slots && i < int(sc.sprites.size()); ++i) {
        const RectF slot = ui.place(RectF{124 + float(i) * 98.0f, 680, 86, 72}, Anchor::Bottom);
        r.fill_rect(slot, 0xff302820u);
        int tw = 0, th = 0;
        if (!r.texture_size(sc.sprites[size_t(i)], tw, th)) continue;
        const RectI fit = fit_letterbox(tw, th, int(slot.w), int(slot.h));
        r.draw_sprite(sc.sprites[size_t(i)], RectI{0, 0, tw, th},
                      RectF{slot.x + float(fit.x), slot.y + float(fit.y), float(fit.w), float(fit.h)});
    }
    // Laufstreifen oben links, auf sein Feld beschnitten (set_clip).
    const RectF strip = ui.place(RectF{16, 16, 360, 64}, Anchor::TopLeft);
    r.fill_rect(strip, 0xc0101820u);
    RectI clip{int(std::lround(strip.x)), int(std::lround(strip.y)), int(std::lround(strip.w)),
               int(std::lround(strip.h))};
    r.set_clip(&clip);
    const float step = 70 * ui.scale;
    const float off = std::fmod(t * 60 * ui.scale, step * float(sc.sprites.size() > 0 ? sc.sprites.size() : 1));
    for (size_t i = 0; i < sc.sprites.size() * 2; ++i) {
        const TextureId id = sc.sprites[i % sc.sprites.size()];
        int tw = 0, th = 0;
        r.texture_size(id, tw, th);
        r.draw_sprite(id, RectI{0, 0, tw, th},
                      RectF{strip.x + float(i) * step - off, strip.y + 4 * ui.scale, 60 * ui.scale, 56 * ui.scale});
    }
    r.set_clip(nullptr);
    // Karte oben rechts.
    const RectF map = ui.place(RectF{864, 16, 144, 144}, Anchor::TopRight);
    r.fill_rect(map, 0xc0102010u);
    int gw = 0, gh = 0;
    r.texture_size(sc.ground, gw, gh);
    r.draw_sprite(sc.ground, RectI{0, 0, gw, gh},
                  RectF{map.x + 8 * ui.scale, map.y + 8 * ui.scale, 128 * ui.scale, 128 * ui.scale}, 0xff80ff80u,
                  BlendMode::Alpha);
    // Anzeige.
    const RectF info = ui.place(RectF{16, 92, 4, 4}, Anchor::TopLeft);
    draw_text(r, status, info.x, info.y, 4 * ui.scale, 0xffffffffu);
}

int preview_gfx(const Options& opt, const Vfs& vfs) {
    Window window("Sacred Gold (re-sacredgold): Renderer", opt.width, opt.height);
    DisplayControl display(opt);
    std::unique_ptr<Renderer> r = display.open(window);

    // Texturen aus texture.pak, abwechselnd als ARGB8888 und A4R4G4B4 angelegt. Vorgabe: feste Namen (Bildnisse,
    // Schmuck, Runen mit Alpha); mit -first <n> stattdessen die nächsten passenden ab Eintrag n.
    Scene sc;
    {
        TextureArchive tex(vfs.require("PAK/texture.pak"));
        auto load = [&](int i) -> TextureId {
            if (i < 0 || uint32_t(i) >= tex.count()) return 0;
            const TextureInfo& in = tex.info(uint32_t(i));
            if (in.format == kTexEmpty || in.width > 512 || in.height > 512) return 0;
            try {
                const Image img = tex.decode(uint32_t(i));
                const TexelFormat fmt = (sc.sprites.size() & 1) ? TexelFormat::Argb4444 : TexelFormat::Argb8888;
                const TextureId id = r->create_texture(img, fmt);
                if (id)
                    log_line("gfx: Textur %d %s %dx%d als %s", i, in.name.c_str(), img.width, img.height,
                             fmt == TexelFormat::Argb4444 ? "A4R4G4B4" : "A8R8G8B8");
                return id;
            } catch (const std::exception& e) {
                log_line("gfx: Textur %d: %s", i, e.what());
                return 0;
            }
        };
        if (const char* f = arg_value("-first")) {
            for (int i = std::atoi(f); uint32_t(i) < tex.count() && sc.sprites.size() < 12; i += 7)
                if (const TextureId id = load(i)) sc.sprites.push_back(id);
        } else {
            const char* names[] = {"GUI_PORTRAIT01.TGA", "GUI_HERO_SERA1.TGA",     "AMULETT_SONNE_EDELSTEIN.TGA",
                                   "GUI_PORTRAIT05.TGA", "RUNESHIELD4.TGA",        "ELEMENTSTEIN01.TGA",
                                   "GUI_PORTRAIT09.TGA", "HQ_FIREELEMENT.TGA",     "GUI_SPELL_FLEISCHSTEIN.TGA",
                                   "GUI_PORTRAIT13.TGA", "GUI_MAIN_ORNAMENT1.TGA", "GUI_MAIN_ICONS.TGA"};
            for (const char* n : names)
                if (const TextureId id = load(tex.find(n))) sc.sprites.push_back(id);
            sc.ground = load(tex.find("B_WATER04.TGA"));
            sc.wall = load(tex.find("DOOR_WALDBURG01.TGA"));
        }
    }
    if (sc.sprites.empty()) throw std::runtime_error("keine Textur aus texture.pak geladen");
    if (!sc.ground) sc.ground = sc.sprites[sc.sprites.size() > 2 ? 2 : 0];
    if (!sc.wall) sc.wall = sc.sprites[sc.sprites.size() > 3 ? 3 : 0];
    sc.glow = r->create_texture(make_glow(64));

    Clock clock;
    bool shot_done = false;
    bool prev_f2 = false, prev_f3 = false;
    size_t res_index = 0;
    int frames = 0;
    double fps_since = 0;
    int fps = 0;
    while (window.pump_messages()) {
        const double now = clock.seconds();
        if (opt.quit_after > 0 && now > opt.quit_after) break;
        display.handle_toggle(window, *r);
        const bool f2 = window.key_down(VK_F2), f3 = window.key_down(VK_F3);
        if (f2 && !prev_f2) {
            res_index = (res_index + 1) % (sizeof(kResolutions) / sizeof(kResolutions[0]));
            display.set_windowed_size(*r, kResolutions[res_index].w, kResolutions[res_index].h);
        }
        if (f3 && !prev_f3) {
            DisplaySettings s = r->display();
            s.vsync = !s.vsync;
            r->apply_display(s);
        }
        prev_f2 = f2;
        prev_f3 = f3;

        if (!r->begin_frame(0xff182028u)) {
            sleep_ms(20);
            continue;
        }
        const float t = float(now);
        draw_ground(*r, sc, t);
        const float W = float(r->width()), H = float(r->height());
        draw_spinning_walls(*r, sc, t, W * 0.32f, H * 0.5f);
        draw_fan(*r, sc, t, W * 0.68f, H * 0.5f);
        draw_effects(*r, sc, t);
        char status[96];
        std::snprintf(status, sizeof(status), "%s %dx%d %d FPS%s", std::strcmp(r->name(), "GDI") == 0 ? "GDI" : "D3D9",
                      r->width(), r->height(), fps, r->display().vsync ? " VSYNC" : "");
        draw_ui(*r, sc, t, status);

        const bool want_shot = !opt.shot_path.empty() && !shot_done && now >= opt.shot_at;
        Image shot;
        r->end_frame(want_shot ? &shot : nullptr);
        if (want_shot) {
            if (shot.empty())
                log_line("gfx: Bild ließ sich nicht auslesen");
            else
                save_bmp(opt.shot_path, shot);
            log_line("Bild gespeichert: %s (%dx%d, %s)", opt.shot_path.c_str(), shot.width, shot.height, r->name());
            shot_done = true;
            if (opt.quit_after <= 0) break;
        }
        ++frames;
        if (now - fps_since >= 1.0) {
            fps = int(std::lround(double(frames) / (now - fps_since)));
            log_line("gfx: %d Bilder/s, %s %s %dx%d, VSync %s", fps, r->name(), window_mode_name(r->display().mode),
                     r->width(), r->height(), r->display().vsync ? "an" : "aus");
            frames = 0;
            fps_since = now;
        }
    }
    return 0;
}

}  // namespace

SACRED_PREVIEW("gfx",
               "Renderer: Sprites, Dreiecke mit Z, Mischmodi [-renderer d3d9|gdi] [-fullscreen] [-exclusive] "
               "[-vsync 0|1]; Alt+Enter, F2 Auflösung, F3 VSync",
               preview_gfx);

}  // namespace sacred
