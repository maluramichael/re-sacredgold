// sacred.exe: eigenständige Engine für Sacred Gold (Ascaron, 2004/2005), liest die Original-Spieldaten.
// Liegt im Spielverzeichnis oder bekommt es per -data <pfad>.
//   sacred.exe [-data <spielverzeichnis>] [-mods <ordner>] [-res 1280x720] [-quit <sekunden>]
//              [-shot <datei.bmp> [-shot-at <sekunden>]] [-gallery <erste textur>] [-tile <pixel>]
// Stand Meilenstein 1: Prüfansicht der Texturen aus PAK/texture.pak. Bild auf/ab blättert, Esc beendet.
#include <windows.h>

#include <algorithm>
#include <exception>
#include <map>
#include <memory>
#include <string>

#include "app.h"
#include "assets/texture.h"
#include "assets/vfs.h"
#include "core/file.h"
#include "core/log.h"
#include "platform/window.h"

namespace sacred {
namespace {

std::string find_game_dir(const Options& opt) {
    if (!opt.data_dir.empty()) return opt.data_dir;
    const std::string exe = exe_directory();
    if (looks_like_game_dir(exe)) return exe;
    // Entwicklung: .local/bin/sacred.exe, Spieldaten in .local/game
    const std::string dev = path_join(exe, "..\\game");
    if (looks_like_game_dir(dev)) return dev;
    return exe;
}

// Zeichnet eine Seite Texturen als Raster, Kacheln mit Schachbrett darunter (zeigt Durchsichtigkeit).
void draw_gallery(Image& screen, const TextureArchive& tex, int start, int tile, std::map<int, Image>& cache) {
    std::fill(screen.pixels.begin(), screen.pixels.end(), 0xff202020u);
    const int gap = 4;
    const int cols = (std::max)(1, (screen.width - gap) / (tile + gap));
    const int rows = (std::max)(1, (screen.height - gap) / (tile + gap));
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            const int idx = start + r * cols + c;
            if (idx < 0 || uint32_t(idx) >= tex.count()) continue;
            const int x = gap + c * (tile + gap), y = gap + r * (tile + gap);
            for (int ty = 0; ty < tile; ++ty)
                for (int tx = 0; tx < tile; ++tx)
                    if (x + tx < screen.width && y + ty < screen.height)
                        screen.at(x + tx, y + ty) = ((tx / 8 + ty / 8) & 1) ? 0xff606060u : 0xff404040u;
            auto it = cache.find(idx);
            if (it == cache.end()) {
                Image img;
                try {
                    img = tex.decode(uint32_t(idx));
                } catch (const std::exception& e) {
                    log_line("Textur %d: %s", idx, e.what());
                }
                it = cache.emplace(idx, std::move(img)).first;
            }
            const Image& img = it->second;
            if (img.empty()) continue;
            // Seitenverhältnis halten.
            int w = tile, h = tile;
            if (img.width > img.height) h = tile * img.height / img.width;
            else w = tile * img.width / img.height;
            blit_scaled_alpha(screen, img, x + (tile - w) / 2, y + (tile - h) / 2, w, h);
        }
    }
}

int run(const Options& opt) {
    const std::string game = find_game_dir(opt);
    const std::string mods = opt.mods_dir.empty() ? path_join(exe_directory(), "mods") : opt.mods_dir;
    Vfs vfs(game, mods);
    log_line("Spielverzeichnis: %s", game.c_str());
    for (const std::string& r : vfs.roots()) log_line("Datenwurzel: %s", r.c_str());

    TextureArchive tex(vfs.require("PAK/texture.pak"));
    log_line("texture.pak: %u Texturen", tex.count());

    Image screen(opt.width, opt.height);
    Window window("Sacred Gold (re-sacredgold)", opt.width, opt.height);
    std::map<int, Image> cache;
    int start = opt.gallery_start;
    int drawn_start = -1;
    bool prev_next = false, prev_back = false;
    Clock clock;
    bool shot_done = false;
    while (window.pump_messages()) {
        const double now = clock.seconds();
        if (opt.quit_after > 0 && now > opt.quit_after) break;
        const int cols = (std::max)(1, (opt.width - 4) / (opt.gallery_tile + 4));
        const int rows = (std::max)(1, (opt.height - 4) / (opt.gallery_tile + 4));
        const bool next = window.key_down(VK_NEXT), back = window.key_down(VK_PRIOR);
        if (next && !prev_next) start = (std::min)(int(tex.count()) - 1, start + cols * rows);
        if (back && !prev_back) start = (std::max)(0, start - cols * rows);
        prev_next = next;
        prev_back = back;
        if (start != drawn_start) {
            if (cache.size() > 2000) cache.clear();
            draw_gallery(screen, tex, start, opt.gallery_tile, cache);
            drawn_start = start;
        }
        window.present(screen);
        if (!opt.shot_path.empty() && !shot_done && now >= opt.shot_at) {
            save_bmp(opt.shot_path, screen);
            log_line("Bild gespeichert: %s", opt.shot_path.c_str());
            shot_done = true;
            if (opt.quit_after <= 0) break;
        }
        Sleep(10);
    }
    return 0;
}

}  // namespace
}  // namespace sacred

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    using namespace sacred;
    log_open(path_join(exe_directory(), "sacred.log"));
    try {
        return run(parse_options());
    } catch (const std::exception& e) {
        log_line("Fehler: %s", e.what());
        MessageBoxA(nullptr, e.what(), "Sacred (re-sacredgold)", MB_ICONERROR | MB_OK);
        return 1;
    }
}
