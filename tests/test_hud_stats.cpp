// The statistics window: rows, To Hit and the damages (docs/module-hud.md "Statistics window: To Hit and Combat Arts").
#include <cstdio>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "game/hero_character.h"
#include "gamedata/gamedata.h"
#include "gamedata/original_save.h"
#include "hud/hud_layout.h"
#include "hud/hud_text.h"
#include "oracle_path.h"
#include "rules/arts.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::string range(int least, int most) {
    return std::to_string(least) + "-" + std::to_string(most);
}

}  // namespace

// The lower part of the statistics window writes every row, also for a hero whose values are 0.
SACRED_TEST(hud_stats_rows_of_zero) {
    const std::vector<hud::StatsText> rows = hud::stats_lower_part(GameData(), hud::StatsView());
    auto value = [&rows](float y) {
        for (const hud::StatsText& t : rows)
            if (t.right && t.x == 248 && t.y == y) return t.text;
        return std::string("missing");
    };
    check(value(hud::kStatsRowD) == "0%", "To Hit: " + value(hud::kStatsRowD));
    check(value(hud::kStatsRowWeapon) == "0-0", "Weapon: " + value(hud::kStatsRowWeapon));
    check(value(hud::kStatsRowArts) == "0-0", "Combat Arts: " + value(hud::kStatsRowArts));
    check(value(hud::kStatsRowResist) == "0", "Resistance: " + value(hud::kStatsRowResist));
    check(value(hud::kStatsRowA) != "missing", "the label To Hit has a place");
}

// To Hit is the chance against the foe killed last. A save of the original made after the first kill keeps its own
// number: 70 % for A 28 against D 12.
SACRED_TEST_DATA(hud_stats_to_hit) {
    const Vfs vfs(game_dir, "");
    const GameData data = GameData::load(vfs);
    game::HeroCharacter hero(data, 1);
    check(hud::stats_view(hero).hit_chance == 0, "0 before the first kill");
    const std::string path = path_join(sacred::test::oracle_saves_dir(game_dir), "GAME00-kampf.PAK");
    if (!file_exists(path)) {
        std::printf("     skipped: save of the original missing: %s\n", path.c_str());
        return;
    }
    const std::vector<uint8_t> bytes = read_file(path);
    const LastFoe foe = read_original_save(ByteView(bytes.data(), bytes.size())).hero.last_foe;
    check(foe.type == 313 && foe.defense == 12, "the thief 313 with D 12");
    hero.set_last_foe(foe);
    const int chance = hud::stats_view(hero).hit_chance;
    check(chance == 70, std::to_string(chance) + " % (original 70 %)");
}

// The Dark Elf's fixed weapon counts half in the window (seen in the original: 11-19).
SACRED_TEST_DATA(hud_stats_damages) {
    const Vfs vfs(game_dir, "");
    const GameData g = GameData::load(vfs);
    const hud::StatsView elf = hud::stats_view(game::HeroCharacter(g, 4));
    check(elf.damage_min == 11 && elf.damage_max == 19,
          "Dark Elf " + range(elf.damage_min, elf.damage_max) + " (original 11-19)");
    // Each art of each class: finite, the least not above the most, and never a negative line.
    int arts = 0;
    for (const uint32_t cls : {1u, 2u, 3u, 4u, 5u, 6u, 8u, 9u}) {
        game::HeroCharacter hero(g, cls);
        for (int id = 1; id < 1104; ++id) {
            if (!rules::known_spell(id) && !rules::known_weapon_art(id)) continue;
            hero.learn_art(id >= 1000 ? 2 : 1, uint16_t(id), 1);
            hero.art_bar().ids[0] = uint16_t(id);
            hero.art_bar().selected = 0;
            const hud::StatsView v = hud::stats_view(hero);
            if (v.art_min < 0 || v.art_max < v.art_min || v.art_max > 5000)
                check(false, "art " + std::to_string(id) + ": " + range(v.art_min, v.art_max));
            arts += v.art_max > 0;
        }
    }
    check(arts > 500, std::to_string(arts) + " arts with a damage");
}
