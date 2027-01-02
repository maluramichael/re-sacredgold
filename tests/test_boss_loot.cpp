// The loot of the bosses (0x533E2E, 0x5516B0): one test for each case of the switch.
#include <algorithm>
#include <cstdio>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "gamedata/gamedata.h"
#include "rules/boss_loot.h"
#include "rules/item_rules.h"
#include "rules/item_sets.h"

using namespace sacred;
using namespace sacred::rules;
using sacred::test::check;

namespace {

constexpr uint32_t kGold = 5133;

const LootTables& tables(const std::string& game_dir) {
    static std::unique_ptr<GameData> g;
    static std::unique_ptr<LootTables> t;
    if (!g) {
        const Vfs vfs(game_dir, "");
        g = std::make_unique<GameData>(GameData::load(vfs));
        t = std::make_unique<LootTables>(*g);
    }
    return *t;
}

DropContext boss(uint32_t type) {
    DropContext c;
    c.creature_type = type;
    c.boss = true;
    c.creature_level = 40;
    c.hero_level = 40;
    c.hero_class = kGladiator;
    return c;
}

struct Result : BossChange {
    int gold() const {
        return int(std::count_if(out.begin(), out.end(), [](const DropItem& d) { return d.type == kGold; }));
    }
    std::vector<DropItem> items() const {
        std::vector<DropItem> v;
        for (const DropItem& d : out)
            if (d.kind == DropItem::Item) v.push_back(d);
        return v;
    }
};

Result kill(const LootTables& t, Random& r, const DropContext& c) {
    Result res;  // from 3 calls and a bonus of 50
    res.calls = 3;
    res.bonus = 50;
    roll_boss_loot(t, r, c, res);
    return res;
}

int quality_of(const DropItem& d) {
    return int((d.values.flags >> 16) & 0xF);
}

// Bonus, calls, and with a treasure the piles, the share of kills with an item, its level and its quality.
struct Expected {
    int bonus = 0;
    std::set<int> calls;
    int chance = 0, jitter = 0;
};
void expect(const LootTables& t, uint32_t type, const Expected& want) {
    Random r(type);
    std::set<int> seen;
    int wrong = 0, with_item = 0, top_level = 0;
    const int kills = 400;
    for (int i = 0; i < kills; ++i) {
        const Result k = kill(t, r, boss(type));
        seen.insert(k.calls - 3);
        if (k.bonus != 50 + want.bonus || k.gold() != (want.chance ? 8 : 0)) ++wrong;
        const std::vector<DropItem> items = k.items();
        if (items.size() > (want.chance ? 2u : 0u)) ++wrong;
        with_item += items.empty() ? 0 : 1;
        for (const DropItem& d : items) {
            top_level = std::max(top_level, d.level);
            if (d.level < 40 || d.level > 40 + want.jitter) ++wrong;
            // The second round halves the keys to 6 or 7; where a family pays for no further bonus it stays below.
            if (16 - d.quality_key < 6 || quality_of(d) < 4) ++wrong;
        }
    }
    const std::string name = "type " + std::to_string(type);
    std::printf("     %s: %d of %d kills with an item of the treasure, levels to %d\n", name.c_str(), with_item, kills,
                top_level);
    check(wrong == 0 && seen == want.calls, name + ": bonus, calls, eight piles, level and quality of the treasure");
    check(
        want.chance ? top_level == 40 + want.jitter && with_item * 1000 > kills * want.chance * 9 / 10 : with_item == 0,
        name + ": as many items as the chance gives");
}

}  // namespace

SACRED_TEST_DATA(loot_boss_dragon) {
    expect(tables(game_dir), 52, {60, {2, 3}, 500, 2});
}
SACRED_TEST_DATA(loot_boss_god) {
    expect(tables(game_dir), 144, {60, {2, 3}, 500, 2});
}
SACRED_TEST_DATA(loot_boss_crab_queen) {
    expect(tables(game_dir), 348, {60, {2, 3}, 500, 2});
}
SACRED_TEST_DATA(loot_boss_big_demon) {
    expect(tables(game_dir), 53, {75, {3, 4}, 750, 10});
}
SACRED_TEST_DATA(loot_boss_second_big_demon) {
    expect(tables(game_dir), 94, {60, {3, 4}, 250, 2});
}
SACRED_TEST_DATA(loot_boss_ice_dragon) {
    expect(tables(game_dir), 74, {60, {3, 4}, 500, 2});
}
SACRED_TEST_DATA(loot_boss_undead_dragon) {
    expect(tables(game_dir), 88, {50, {3, 4}, 500, 2});
}
SACRED_TEST_DATA(loot_boss_named_dragons) {
    expect(tables(game_dir), 100, {60, {3, 4}, 500, 2});
    expect(tables(game_dir), 101, {60, {3, 4}, 500, 2});
    expect(tables(game_dir), 102, {60, {3, 4}, 500, 2});
    expect(tables(game_dir), 103, {50, {3, 4}, 500, 2});
}
SACRED_TEST_DATA(loot_boss_demon_princes) {
    for (const uint32_t type : {185u, 250u, 251u, 252u}) expect(tables(game_dir), type, {60, {2, 3}, 1000, 2});
}
SACRED_TEST_DATA(loot_boss_giant_spider) {
    expect(tables(game_dir), 55, {35, {0}, 0, 0});
}
SACRED_TEST_DATA(loot_boss_queens) {
    expect(tables(game_dir), 336, {50, {2, 3}, 0, 0});
    expect(tables(game_dir), 338, {50, {2, 3}, 0, 0});
    expect(tables(game_dir), 247, {25, {1, 2}, 0, 0});
    expect(tables(game_dir), 354, {25, {1, 2}, 0, 0});
}

SACRED_TEST_DATA(loot_boss_medusa_and_giant) {
    const LootTables& t = tables(game_dir);
    for (const uint32_t type : {136u, 137u}) {
        Random r(type);
        int dolls = 0, wrong = 0, second = 0;
        DropContext c = boss(type);
        for (int i = 0; i < 5200; ++i) {
            const Result k = kill(t, r, c);
            if (k.bonus != (type == 136 ? 100 : 50) || k.calls != 3) ++wrong;
            dolls += k.out.size() == 1 && k.out[0].type == kVoodooDoll ? 1 : 0;
        }
        c.doll_exists = true;
        for (int i = 0; i < 1000; ++i) second += int(kill(t, r, c).out.size());
        std::printf("     type %u: %d dolls in 5200 kills\n", type, dolls);
        check(wrong == 0 && dolls > 140 && dolls < 260, "one kill in 26 leaves the doll");
        check(second == 0, "no second doll");
    }
}

SACRED_TEST_DATA(loot_boss_child_of_the_god) {
    const LootTables& t = tables(game_dir);
    Random r(145);
    const Result k = kill(t, r, boss(145));
    const Balance b = t.balance();
    check(k.calls == b.i(bal::WurfAnzahl) && k.bonus == 50 - b.i(bal::ITBonusBoss) && k.out.empty(),
          "the child of the god drops like a common creature");
}

SACRED_TEST_DATA(loot_boss_anducar) {
    const LootTables& t = tables(game_dir);
    Random r(182);
    int wrong = 0, pieces = 0, own = 0;
    std::set<int> sets;
    std::set<uint32_t> own_types;
    for (int i = 0; i < 3000; ++i) {
        const Result k = kill(t, r, boss(182));
        if (k.calls != 0 || k.out.size() != 1) {
            ++wrong;
            continue;
        }
        const uint32_t type = k.out[0].type;
        if (const int set = t.sets().set_of(type)) {
            ++pieces;
            sets.insert(set);
        } else {
            ++own;
            own_types.insert(type);
        }
    }
    std::printf("     %d pieces of %zu sets, %d uniques of the hero, %d wrong\n", pieces, sets.size(), own, wrong);
    check(wrong == 0 && sets.size() > 50, "one piece of any set and nothing else");
    check(own > 150 && own < 420 && own_types == std::set<uint32_t>{7920},
          "six sets stand for the Gladiator's own unique");
}

SACRED_TEST_DATA(loot_boss_anducars_demon) {
    const LootTables& t = tables(game_dir);
    Random r(183);
    int wrong = 0, uniques = 0, items = 0;
    const int kills = 300;
    for (int i = 0; i < kills; ++i) {
        const Result k = kill(t, r, boss(183));
        if (k.calls != 0 || k.gold() != 48) ++wrong;
        for (const DropItem& d : k.items()) {
            ++items;
            if (quality_of(d) == 15)
                ++uniques;
            else if (d.level < 40 || d.level > 65)
                ++wrong;
        }
    }
    std::printf("     %d items and %d uniques in %d kills\n", items, uniques, kills);
    check(wrong == 0 && items > 6 * kills, "six treasures with 48 piles and at least an item each");
    check(uniques > kills / 10 && uniques < kills / 2, "a unique in about one kill of three");
}

// The extra loot arrives through the general drop, and only for a creature marked as a boss.
SACRED_TEST_DATA(loot_boss_through_the_drop) {
    const LootTables& t = tables(game_dir);
    int piles[2] = {};
    for (const bool marked : {false, true}) {
        DropContext c = boss(52);
        c.boss = marked;
        c.art_levels = 100000;
        Random r(52);
        for (int i = 0; i < 300; ++i)
            for (const DropItem& d : roll_drops(t, r, c)) piles[marked ? 1 : 0] += d.type == kGold ? 1 : 0;
    }
    std::printf("     piles of 300 dragons: %d without the mark, %d with it\n", piles[0], piles[1]);
    check(piles[1] >= 2400 && piles[0] < 300, "eight piles more for each boss");
}
