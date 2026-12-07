// Prüfansicht Texturen (Meilenstein 1): "sacred.exe -preview textures [-gallery <erste>] [-tile <pixel>]".
// Bild auf/ab blättert, Esc beendet. Schachbrett unter den Kacheln zeigt Durchsichtigkeit.
#include <algorithm>
#include <cstdlib>
#include <exception>
#include <map>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "core/log.h"
#include "platform/window.h"
#include "preview.h"

namespace sacred {
namespace {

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
            int w = tile, h = tile;  // Seitenverhältnis halten
            if (img.width > img.height)
                h = tile * img.height / img.width;
            else
                w = tile * img.width / img.height;
            blit_scaled_alpha(screen, img, x + (tile - w) / 2, y + (tile - h) / 2, w, h);
        }
    }
}

int preview_textures(const Options& opt, const Vfs& vfs) {
    TextureArchive tex(vfs.require("PAK/texture.pak"));
    log_line("texture.pak: %u Texturen", tex.count());
    const char* g = arg_value("-gallery");
    const char* t = arg_value("-tile");
    int start = g ? std::atoi(g) : 0;
    const int tile = (std::max)(16, t ? std::atoi(t) : 128);
    std::map<int, Image> cache;
    int drawn = -1;
    bool prev_next = false, prev_back = false;
    return run_image_view(opt, "Sacred Gold (re-sacredgold): Texturen", [&](Image& screen, Window& window, double) {
        const int page =
            (std::max)(1, (screen.width - 4) / (tile + 4)) * (std::max)(1, (screen.height - 4) / (tile + 4));
        const bool next = window.key_down(VK_NEXT), back = window.key_down(VK_PRIOR);
        if (next && !prev_next) start = (std::min)(int(tex.count()) - 1, start + page);
        if (back && !prev_back) start = (std::max)(0, start - page);
        prev_next = next;
        prev_back = back;
        if (start != drawn) {
            if (cache.size() > 2000) cache.clear();
            draw_gallery(screen, tex, start, tile, cache);
            drawn = start;
        }
        return true;
    });
}

}  // namespace

SACRED_PREVIEW("textures", "Texturen aus PAK/texture.pak [-gallery <erste>] [-tile <pixel>]", preview_textures);

}  // namespace sacred
