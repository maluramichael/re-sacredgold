// Prüfansicht Welt (Meilenstein 2): "sacred.exe -preview world [-sector X,Y] [-cell x,y] [-zoom z]".
// Pfeiltasten oder WASD scrollen (Umschalt schneller), Bild auf/ab zoomt, F1 bis F4 schalten Bodenauflagen,
// Statics, Schatten und Flüssigkeiten, Esc beendet. Ohne Angabe steht die Kamera vor der Kapelle des Klosters
// im Startgebiet des Seraphim (Sektor 50,39, Zelle 3237,2520: die Stufen der Kapelle liegen bei 3237,2522,
// OpenSacred docs/re/drawing.md "An object's layer").
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <exception>

#include "assets/vfs.h"
#include "core/log.h"
#include "platform/window.h"
#include "preview.h"
#include "world/world.h"

namespace sacred {
namespace {

bool parse_pair(const char* s, int& a, int& b) {
    return s && std::sscanf(s, "%d,%d", &a, &b) == 2;
}

int preview_world(const Options& opt, const Vfs& vfs) {
    WorldData world(vfs);
    log_line("Welt: %u Sektoren, %u Statics, %u Bodenauflagen, %u Kacheln, %u Sprites, %u Typen", world.sectors.count(),
             world.statics.count(), world.floors.count(), world.tiles.count(), world.sprites.count(),
             world.items.used_count());
    double cx = 3237, cy = 2520;
    int a = 0, b = 0;
    if (parse_pair(arg_value("-sector"), a, b)) {
        cx = a * kSectorCells + kSectorCells / 2;
        cy = b * kSectorCells + kSectorCells / 2;
    }
    if (parse_pair(arg_value("-cell"), a, b)) {
        cx = a;
        cy = b;
    }
    double zoom = 1.0;
    if (const char* z = arg_value("-zoom")) zoom = (std::max)(0.1, std::atof(z));
    // Kamera in Weltpixeln: Mitte der Zelle.
    double cam_x = cell_world_x(cx, cy), cam_y = cell_world_y(cx, cy);
    WorldRenderer renderer(world);
    bool prev_keys[4] = {}, prev_zoom_in = false, prev_zoom_out = false;
    double title_timer = 0;
    double time = 0;
    return run_image_view(opt, "Sacred Gold (re-sacredgold): Welt", [&](Image& screen, Window& window, double dt) {
        time += dt;
        const double speed = (window.key_down(VK_SHIFT) ? 3000.0 : 900.0) / zoom;
        if (window.key_down(VK_LEFT) || window.key_down('A')) cam_x -= speed * dt;
        if (window.key_down(VK_RIGHT) || window.key_down('D')) cam_x += speed * dt;
        if (window.key_down(VK_UP) || window.key_down('W')) cam_y -= speed * dt;
        if (window.key_down(VK_DOWN) || window.key_down('S')) cam_y += speed * dt;
        const bool zin = window.key_down(VK_PRIOR), zout = window.key_down(VK_NEXT);
        if (zin && !prev_zoom_in) zoom = (std::min)(2.0, zoom * 1.25);
        if (zout && !prev_zoom_out) zoom = (std::max)(0.1, zoom / 1.25);
        prev_zoom_in = zin;
        prev_zoom_out = zout;
        bool* toggles[4] = {&renderer.draw_floors, &renderer.draw_statics, &renderer.draw_shadows,
                            &renderer.draw_liquids};
        for (int i = 0; i < 4; ++i) {
            const bool k = window.key_down(VK_F1 + i);
            if (k && !prev_keys[i]) *toggles[i] = !*toggles[i];
            prev_keys[i] = k;
        }
        renderer.render(screen, cam_x, cam_y, time, zoom);
        title_timer -= dt;
        if (title_timer <= 0) {
            title_timer = 0.25;
            // Zelle unter der Bildmitte: cx = (X / 48 + Y / 24) / 2, cy = (Y / 24 - X / 48) / 2.
            const double gx = (cam_x / 48.0 + cam_y / 24.0) / 2.0, gy = (cam_y / 24.0 - cam_x / 48.0) / 2.0;
            const RenderStats& s = renderer.stats();
            char title[256];
            std::snprintf(title, sizeof(title),
                          "Sacred Gold (re-sacredgold): Welt, Sektor %d,%d, Zelle %d,%d, Zoom %.2f, %d Sprites, %d "
                          "Miniaturen, %d Schatten, %d Auflagen",
                          int(gx) / kSectorCells, int(gy) / kSectorCells, int(gx), int(gy), zoom, s.sprites,
                          s.miniatures, s.shadows, s.floor_patches);
            SetWindowTextA(window.handle(), title);
        }
        return true;
    });
}

}  // namespace

SACRED_PREVIEW("world", "Welt in Schrägansicht [-sector X,Y] [-cell x,y] [-zoom z], Pfeile/WASD scrollen",
               preview_world);

}  // namespace sacred
