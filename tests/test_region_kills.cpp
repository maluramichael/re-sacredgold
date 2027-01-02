// The kills that bring the boss of a region (engine/game/region_kills.h, docs/combat/region-bosses.md): the
// counter of the region falls with each kill, its final battle is called once, the quest of the boss can be finished.
#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "game/combat.h"
#include "game/region_kills.h"
#include "game/save_io.h"
#include "game/savegame.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "interact/interaction.h"
#include "script/interpreter.h"

using namespace sacred;
using sacred::test::check;

namespace {

constexpr int kWolf = 512;
constexpr double kFrame = 1.0 / 60.0;

struct Hunt {
    game::GameSession s;
    interact::Interaction in;

    Hunt(const Vfs& vfs, const game::SessionConfig& cfg) : s(vfs, cfg), in(s) { s.load_all(); }

    void run(int frames) {
        for (int i = 0; i < frames; ++i) {
            s.update(kFrame);
            in.update(kFrame);
        }
    }

    int hero_area() {
        const game::Hero& h = s.game().hero();
        const SectorKey* key = s.store().archive().find(h.cell_x() >> 6, h.cell_y() >> 6);
        return key ? key->area : 0;
    }

    // Leaves so many kills until the limit.
    void set_distance(int area, uint32_t wanted) {
        const uint32_t now = s.region_kills().of_area(area)->remaining;
        s.region_kills().count(area, now - (game::RegionKills::kFinalBattle - 1 + wanted));
    }

    uint32_t add_foe(int32_t type) {
        const game::Hero& h = s.game().hero();
        game::Creature c;
        c.type = type;
        c.hostile = true;
        c.flags = 1;
        c.flags_set = true;
        c.origin = game::Origin::Script;
        c.x = c.home_x = h.x + 60;
        c.y = c.home_y = h.y;
        c.floor = c.home_floor = h.floor;
        return s.population().add_creature(c).id;
    }

    // One foe beside the hero dies by the hero's hand.
    void hunt(int32_t type) {
        add_foe(type);
        kills += s.combat().cheat_kill_in_sight();
        run(2);
    }

    bool quest_has(int quest, uint32_t flag) { return (s.interpreter().quest_flags(quest) & flag) != 0; }

    std::vector<uint32_t> bosses(int quest) {
        std::vector<uint32_t> ids;
        for (const game::Creature& c : s.population().creatures())
            if (!c.gone && !c.dead && c.death_function == "gr" + std::to_string(quest)) ids.push_back(c.id);
        return ids;
    }

    int shown(const std::string& key) const {
        int n = 0;
        for (const interact::InfoLine& l : in.info_lines()) n += l.key == key;
        return n;
    }

    int kills = 0;
};

game::SessionConfig seraphim() {
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.seed = 9334;
    cfg.sync_sectors = true;
    return cfg;
}

std::vector<BalanceRegion> two_regions() {
    std::vector<BalanceRegion> table(4);  // the first row is empty, the last one unused
    table[1].areas[0] = 5;
    table[1].areas[1] = 16;
    table[1].kills = 1002;
    table[1].index = 1;
    table[2].areas[0] = 16;
    table[2].areas[1] = 25;
    table[2].kills = 3000;
    table[2].index = 2;
    return table;
}

}  // namespace

SACRED_TEST(region_kills_rule) {
    const std::vector<BalanceRegion> table = two_regions();
    game::RegionKills kills;
    kills.start(table);
    check(kills.count(0).region == 0 && kills.count(99).region == 0 && !kills.of_area(0) && !kills.of_area(99),
          "areas without a region count nothing");
    check(kills.count(5).region == 0 && kills.count(16).region == 0 && kills.of_area(5)->remaining == 1000,
          "1000 left: no call yet, and an area of two regions belongs to the first");
    const game::RegionKills::Call first = kills.count(5);
    check(first.region == 1 && !first.last, "999 left: region 1 calls");
    check(kills.count(5).region == 0 && kills.of_area(5)->remaining == 998, "once only, the counter goes on");
    check(kills.count(25, 2999).last && kills.count(25, 50).region == 0 && kills.of_area(25)->remaining == 0,
          "region 2 is the last one, its counter stops at 0");

    game::SaveWriter w;
    kills.write(w);
    const std::vector<uint8_t>& data = w.data();
    game::SaveReader whole(ByteView{data.data(), data.size()});
    const auto saved = game::RegionKills::read(whole);
    game::RegionKills later;
    later.start(table);
    later.restore(saved);
    check(later.of_area(5)->remaining == 998 && later.of_area(5)->called && later.of_area(25)->remaining == 0,
          "written and read");
    later.restore({});
    check(later.of_area(5)->remaining == 1002 && !later.of_area(5)->called, "an older save: full counters");
    later.set_forgets(true);
    later.restore(saved);
    check(later.of_area(5)->remaining == 1002, "original mode: the save is not read");
    size_t refused = 0;
    for (size_t n = 0; n < data.size(); ++n) {
        game::SaveReader cut(ByteView{data.data(), n});
        try {
            game::RegionKills::read(cut);
        } catch (const std::runtime_error&) {
            ++refused;
        }
    }
    check(refused == data.size(), "every cut-off section is refused");
}

SACRED_TEST_DATA(region_kills_call_the_boss) {
    const Vfs vfs(game_dir, "");
    Hunt h(vfs, seraphim());
    h.run(5);
    const int area = h.hero_area();
    const game::RegionKills::Counter* counter = h.s.region_kills().of_area(area);
    check(counter && counter->region == 1 && counter->remaining == 7500,
          "the Seraphim starts in region 1 with 7500 kills, area " + std::to_string(area));
    if (!counter) return;
    h.set_distance(area, 2);

    h.hunt(game::RegionKills::kNotCounted);
    check(counter->remaining == 1001, "creature 71 does not count");
    h.kills = 0;
    for (int tries = 0; tries < 10 && h.kills == 0; ++tries) h.hunt(kWolf);
    check(h.kills == 1 && counter->remaining == 1000 && h.bosses(5081).empty(), "one kill, 1000 left: nothing yet");
    h.hunt(kWolf);
    check(counter->remaining == 999 && h.quest_has(5081, script::kQuestEntered) && h.bosses(5081).size() == 6,
          "the next kill calls RegionCounterZero1: quest 5081 with " + std::to_string(h.bosses(5081).size()) +
              " creatures");
    check(h.shown("UI_REGION_FINALBATTLE") == 1 && !h.in.text("UI_REGION_FINALBATTLE").empty(),
          "the line on the screen: " + h.in.text("UI_REGION_FINALBATTLE"));
    h.hunt(kWolf);
    check(h.bosses(5081).size() == 6 && h.shown("UI_REGION_FINALBATTLE") == 1, "a further kill calls nothing");

    const std::vector<uint8_t> save = game::save_session(h.s);
    const uint32_t left = counter->remaining;
    const auto loaded = [&](bool original) {
        game::SessionConfig cfg = seraphim();
        cfg.region_kills_forget = original;
        auto other = std::make_unique<Hunt>(vfs, cfg);
        std::string error;
        check(game::load_session_state(other->s, ByteView{save.data(), save.size()}, &error), "load: " + error);
        return other;
    };
    const auto kept = loaded(false);
    check(kept->s.region_kills().of_area(area)->remaining == left && kept->s.region_kills().of_area(area)->called,
          "the save keeps the counter");
    check(loaded(true)->s.region_kills().of_area(area)->remaining == 7500, "original mode: full after loading");

    for (const uint32_t id : kept->bosses(5081)) {
        check(!kept->quest_has(5081, script::kQuestFinished), "quest 5081 is open while one of them lives");
        kept->s.combat().script_health(id, 0);
        kept->run(2);
    }
    check(kept->quest_has(5081, script::kQuestFinished), "the group is dead: quest 5081 is finished");
}

// Every region of the table has its quest, and every quest ends with the death of its creatures.
SACRED_TEST_DATA(region_kills_every_region) {
    const Vfs vfs(game_dir, "");
    for (const bool underworld : {false, true}) {
        game::SessionConfig cfg = seraphim();
        cfg.hero.underworld = underworld;
        Hunt h(vfs, cfg);
        for (const BalanceRegion& row : h.s.data().balance.regions) {
            if (row.index == 0) continue;
            const int quest = 5080 + row.index;
            // Not areas[0]: area 16 stands in two rows and counts for the first.
            const uint8_t* area = std::find_if(row.areas, row.areas + 16, [&](uint8_t a) {
                const game::RegionKills::Counter* c = h.s.region_kills().of_area(a);
                return c && c->region == row.index;
            });
            check(area != row.areas + 16 && h.s.region_kills().count(*area, row.kills - 1).region == row.index,
                  row.name_key + " calls its final battle");
            h.s.interpreter().run_function("RegionCounterZero" + std::to_string(row.index));
            const std::vector<uint32_t> ids = h.bosses(quest);
            for (const uint32_t id : ids) {
                h.s.combat().script_health(id, 0);
                h.run(2);
            }
            check(!ids.empty() && h.quest_has(quest, script::kQuestFinished),
                  "quest " + std::to_string(quest) + ": " + std::to_string(ids.size()) + " creatures, finished");
        }
    }
    // The original searches 32 bytes of a row, the 16 areas and the first letters of its name (0x4244F0): no sector
    // has an area as high as a letter.
    game::GameSession s(vfs, seraphim());
    int highest = 0;
    for (int key = 0; key < 100 * 100; ++key)
        if (const SectorKey* k = s.store().archive().find(key % 100, key / 100))
            highest = (std::max)(highest, int(k->area));
    check(highest < 'A', "highest area " + std::to_string(highest));
}
