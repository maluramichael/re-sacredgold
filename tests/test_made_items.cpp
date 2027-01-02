// Made items: the magic bonus and its lists (0x5D4CE0, 0x5E2310, 0x5E3800).
#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "gamedata/gamedata.h"
#include "rules/loot.h"
#include "rules/magic_bonus.h"
#include "rules/random.h"

using namespace sacred;
using namespace sacred::rules;
using sacred::test::check;

namespace {

const GameData& data(const std::string& game_dir) {
    static std::unique_ptr<GameData> g;
    if (!g) {
        const Vfs vfs(game_dir, "");
        g = std::make_unique<GameData>(GameData::load(vfs));
    }
    return *g;
}

// Slots that carry a value or a condition but no effect.
int empty_bonuses(const ItemValues& v) {
    int n = 0;
    for (int s = 0; s < 8; ++s)
        if (v.bonus_effect[s] == 0 && (v.bonus_value[s] != 0 || v.bonus_condition[s] != 0)) ++n;
    return n;
}

}  // namespace

SACRED_TEST_DATA(loot_list_bonus_has_an_effect) {
    const GameData& g = data(game_dir);
    const LootTables lt(g);
    int lists = 0, entries = 0, made = 0, empty = 0;
    for (const WeaponModTemplate& t : g.wpmod.templates) {
        bool with_list = false;
        for (const WeaponModBonus& e : t.bonuses) {
            ++entries;
            if (e.v[3] != 0) ++lists, with_list = true;
        }
        if (!with_list || t.words[0] == 0) continue;
        Random r(9340);
        for (int i = 0; i < 200; ++i) {
            const MadeItem m = make_item(lt, r, t.words[0], 20, Difficulty::Bronze, i % 16);
            made += m.made ? 1 : 0;
            empty += empty_bonuses(m.values);
        }
    }
    std::printf("     %d of %d bonus entries draw from a list, %d items made, %d empty bonuses\n", lists, entries, made,
                empty);
    check(lists > 0 && made > 1000, "the templates have bonuses from lists");
    check(empty == 0, "no bonus without an effect");
}

SACRED_TEST(loot_bonus_lists) {
    int filled = 0, unknown = 0;
    for (uint32_t n = 1; n <= 34; ++n) {
        const std::vector<uint32_t>& list = bonus_list(n);
        filled += list.empty() ? 0 : 1;
        for (const uint32_t e : list)
            if (n <= 13 ? e < 600 || e > 627 : e == 0 || (e > 67 && e < 1000) || e > 1102) ++unknown;
    }
    check(filled == 34 && unknown == 0, "34 lists: skills in 1 to 13, arts in 14 to 34");
    check(bonus_list(0).empty() && bonus_list(35).empty(), "no list 0 and no list 35");
    check(art_hero_type(1078) == kDwarf && art_hero_type(1009) == 0 && art_hero_type(3) == kWoodElf &&
              art_hero_type(1094) == kDaemon,
          "an art names its hero type, one of several classes names none");
}

// One entry that always hits and draws from list 16, on an item for every class and on one for the Gladiator.
SACRED_TEST_DATA(loot_list_bonus_names_the_hero_type) {
    const Balance b(data(game_dir).balance);
    WeaponModTemplate t;
    t.bonuses.push_back({{100, 0, 1u | (1u << 16), 16, 10, 0}});
    Random r(1);
    int wrong = 0;
    for (int i = 0; i < 500; ++i) {
        ItemValues all, own;
        all.flags = kAllHeroesMask;
        own.flags = hero_class_bit(kGladiator);
        roll_magic_bonus(b, r, {t, 21, Difficulty::Bronze}, all);
        roll_magic_bonus(b, r, {t, 21, Difficulty::Bronze}, own);
        const std::vector<uint32_t>& list = bonus_list(16);
        if (std::count(list.begin(), list.end(), all.bonus_effect[0]) != 1) ++wrong;
        if (all.bonus_condition[0] != art_hero_type(all.bonus_effect[0]) << 8 || own.bonus_condition[0] != 0) ++wrong;
        if (all.bonus_value[0] != 3) ++wrong;  // (21 + 9) / 10
    }
    check(wrong == 0, "the effect is from the list, the value from the level, the hero type only on items for all");
}
