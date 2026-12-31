#include "gamedata/hero_save.h"

#include <algorithm>
#include <cstdio>
#include <exception>

#include "core/file.h"
#include "core/log.h"

namespace sacred {

std::string hero_save_dir(const std::string& game_dir) {
    const std::string own = path_join(game_dir, "save");
    if (re::dir_exists(re::native_path(own))) return own;
    return path_join(game_dir, "__support/save/save");
}

std::vector<HeroSave> load_hero_saves(const std::string& dir) {
    std::vector<HeroSave> out;
    for (int slot = 0; slot < kHeroSaveSlots; ++slot) {
        char name[24];
        std::snprintf(name, sizeof(name), "hero%02d.pax", slot);
        const std::string path = path_join(dir, name);
        if (!file_exists(path)) continue;
        try {
            HeroSave h;
            h.slot = slot;
            h.path = path;
            h.summary = HeroTemplate::load(path).summary;
            const uint32_t c = h.summary.hero_class;
            if (c < 1 || c > 9) {
                log_line("Heldendatei %s: unbekannte Klasse %u", path.c_str(), c);
                continue;
            }
            out.push_back(std::move(h));
        } catch (const std::exception& e) {
            log_line("Heldendatei %s: %s", path.c_str(), e.what());
        }
    }
    return out;
}

int hero_save_difficulties(const HeroSummary& s) {
    int highest = 0;
    for (int d = 0; d < 6; ++d)
        if (s.wins[d]) highest = d;
    return std::min(5, std::max(1, highest + 1) + 1);
}

}  // namespace sacred
