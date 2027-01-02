// Creatures of a fill that outlive the hero's visit (engine/game/kept_creatures.h, docs/module-flow.md "Kept
// creatures"): who was killed stays away, who lived comes back as he was, and a visit to another area ends it.
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "game/kept_creatures.h"
#include "game/save_io.h"
#include "game/savegame.h"
#include "game/sector_store.h"
#include "game/session.h"

using namespace sacred;
using sacred::test::check;

namespace {

// Moves only the 3 x 3 of the sector functions. Nothing walks in between, so a creature is known by its place.
struct Visit {
    game::GameSession session;
    Visit(const Vfs& vfs, const game::SessionConfig& cfg) : session(vfs, cfg) { session.load_all(); }

    void go(int sx, int sy) {
        session.sectors().set_center(sx, sy);
        session.run_pending_sectors();
    }

    std::vector<game::Creature> foes(int sx, int sy) const {
        std::vector<game::Creature> out;
        for (const game::Creature& c : session.population().creatures())
            if (!c.gone && !c.dead && c.hostile && c.origin == game::Origin::Fill && c.sector_x() == sx &&
                c.sector_y() == sy)
                out.push_back(c);
        return out;
    }

    const game::Creature* at_place_of(const game::Creature& who) const {
        for (const game::Creature& c : session.population().creatures())
            if (!c.gone && !c.dead && c.type == who.type && c.x == who.x && c.y == who.y) return &c;
        return nullptr;
    }

    int health_at(const game::Creature& who) {
        const game::Creature* c = at_place_of(who);
        const game::CreatureFight* f = c ? session.combat().ensure(c->id) : nullptr;
        return f ? f->health : 0;
    }

    uint64_t fills() const { return session.host().stats().fills; }
};

struct Place {
    int x = -1, y = -1, area = -1;
};

int area_at(const SectorArchive& archive, int sx, int sy) {
    const SectorKey* key = archive.find(sx, sy);
    return key ? key->area : -1;
}

// A sector with foes whose way two sectors to the east stays in one area.
Place find_camp(Visit& v) {
    const SectorArchive& archive = v.session.store().archive();
    for (int sy = 35; sy < 50; ++sy)
        for (int sx = 40; sx < 55; ++sx) {
            const int area = area_at(archive, sx, sy);
            bool same = area > 0;
            for (int y = sy - 1; y <= sy + 1; ++y)
                for (int x = sx - 1; x <= sx + 3; ++x) same = same && area_at(archive, x, y) == area;
            if (!same) continue;
            v.go(sx, sy);
            if (v.foes(sx, sy).size() >= 3) return {sx, sy, area};
        }
    return {};
}

// The hero's start: another area with fills of its own (rabbits).
constexpr int kStartX = 50, kStartY = 39;

game::SessionConfig seraphim() {
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.seed = 9333;
    return cfg;
}

}  // namespace

SACRED_TEST_DATA(kept_creatures_leave_and_return) {
    const Vfs vfs(game_dir, "");
    Visit v(vfs, seraphim());
    const Place camp = find_camp(v);
    check(camp.x >= 0 && camp.area != area_at(v.session.store().archive(), kStartX, kStartY),
          "a camp in another area than the start: " + std::to_string(camp.x) + "," + std::to_string(camp.y));
    if (camp.x < 0) return;

    const std::vector<game::Creature> before = v.foes(camp.x, camp.y);
    const game::Creature &dead = before[0], &hurt = before[1];
    v.session.combat().script_health(dead.id, 0);
    v.session.combat().script_health(hurt.id, 50);
    const int wounds = v.health_at(hurt), level = v.session.combat().fight(hurt.id)->level;

    v.go(camp.x + 2, camp.y);
    check(v.foes(camp.x, camp.y).empty(), "two sectors away nobody stands in the camp");
    const std::vector<uint8_t> save = game::save_session(v.session);

    const auto check_return = [&](Visit& w, const std::string& who) {
        w.go(camp.x, camp.y);
        size_t same = 0;
        for (const game::Creature& c : before) same += w.at_place_of(c) != nullptr;
        check(same == before.size() - 1 && w.foes(camp.x, camp.y).size() == same,
              who + ": " + std::to_string(same) + " foes stand where they stood, of " + std::to_string(before.size()) +
                  ", one was killed");
        check(!w.at_place_of(dead), who + ": the killed one is not back");
        check(w.health_at(hurt) == wounds, who + ": the survivor keeps its wounds, " +
                                               std::to_string(w.health_at(hurt)) + " of " + std::to_string(wounds));
        const game::Creature* back = w.at_place_of(hurt);
        check(back && w.session.combat().fight(back->id)->level == level && back->equipment == hurt.equipment &&
                  back->flags == hurt.flags && back->group == hurt.group,
              who + ": the survivor keeps level, weapons, behaviour and group");
    };
    check_return(v, "returned");

    Visit loaded(vfs, seraphim());
    std::string error;
    check(game::load_session_state(loaded.session, ByteView{save.data(), save.size()}, &error), "load: " + error);
    check_return(loaded, "loaded while away");

    // Emptied after a return: the time of the first leaving stays, so the camp stays empty.
    for (const game::Creature& c : v.foes(camp.x, camp.y)) v.session.combat().script_health(c.id, 0);
    v.go(camp.x + 2, camp.y);
    v.go(camp.x, camp.y);
    check(v.foes(camp.x, camp.y).empty(), "an emptied camp stays empty");

    v.go(kStartX, kStartY);
    v.go(camp.x, camp.y);
    check(!v.foes(camp.x, camp.y).empty(), "after a visit to another area the camp is filled again");
}

// The original's record of a kept creature has no health.
SACRED_TEST_DATA(kept_creatures_original_mode) {
    const Vfs vfs(game_dir, "");
    game::SessionConfig cfg = seraphim();
    cfg.survivors_heal = true;
    Visit v(vfs, cfg);
    const Place camp = find_camp(v);
    check(camp.x >= 0, "a camp");
    if (camp.x < 0) return;
    const game::Creature hurt = v.foes(camp.x, camp.y)[0];
    const int full = v.health_at(hurt);
    v.session.combat().script_health(hurt.id, 50);
    v.go(camp.x + 2, camp.y);
    v.go(camp.x, camp.y);
    const game::Creature* back = v.at_place_of(hurt);
    const game::CreatureFight* fight = back ? v.session.combat().fight(back->id) : nullptr;
    check(fight && fight->health == fight->block.max_health, "original mode: back with all of its health, " +
                                                                 std::to_string(fight ? fight->health : 0) +
                                                                 " (before " + std::to_string(full) + ")");
}

// 0x182EBEC: a network game keeps nothing.
SACRED_TEST_DATA(kept_creatures_network) {
    const Vfs vfs(game_dir, "");
    Visit v(vfs, seraphim());
    const Place camp = find_camp(v);
    check(camp.x >= 0, "a camp");
    if (camp.x < 0) return;
    v.session.kept().set_network(true);
    v.go(camp.x + 2, camp.y);
    const uint64_t fills = v.fills();
    v.go(camp.x, camp.y);
    check(v.fills() > fills && !v.foes(camp.x, camp.y).empty(), "a network game fills at every entering");
}

// The rule alone: which fill makes something, and damaged data in a save.
SACRED_TEST(kept_creatures_rule) {
    game::KeptCreatures::State away;
    away.last_area = 5;
    away.sectors[4245].held = true;
    away.sectors[4245].area = 5;
    away.sectors[4245].creatures.resize(2);
    away.sectors[4245].creatures[1].health = 7;
    game::KeptCreatures kept;
    kept.restore(away);
    check(!kept.begin_fill({4245, 5}), "held, last fill in the same area: nothing is made");
    check(kept.begin_fill({4246, 5}) && kept.state().sectors.count(4245) == 1, "its neighbour fills, the list stays");
    check(kept.begin_fill({3950, 9}) && kept.state().sectors.empty(), "a fill in another area drops it");
    check(kept.begin_fill({4245, 5}), "and the sector fills again");

    game::SaveWriter w;
    game::KeptCreatures::write(w, away);
    std::vector<uint8_t> data = w.data();
    game::SaveReader whole(ByteView{data.data(), data.size()});
    const game::KeptCreatures::State read = game::KeptCreatures::read(whole);
    check(read.last_area == 5 && read.sectors.at(4245).held && read.sectors.at(4245).creatures.at(1).health == 7,
          "written and read");
    int refused = 0;
    for (size_t n = 0; n < data.size(); ++n) {
        game::SaveReader cut(ByteView{data.data(), n});
        try {
            game::KeptCreatures::read(cut);
        } catch (const std::runtime_error&) {
            ++refused;
        }
    }
    check(refused == int(data.size()), "every cut-off section is refused");
}

// 0x495A12 writes the time only for a creature that lives on.
SACRED_TEST_DATA(kept_creatures_none_left) {
    const Vfs vfs(game_dir, "");
    Visit v(vfs, seraphim());
    const Place camp = find_camp(v);
    check(camp.x >= 0, "a camp");
    if (camp.x < 0) return;
    for (const game::Creature& c : v.session.population().creatures())
        if (!c.gone && c.sector_x() == camp.x && c.sector_y() == camp.y && c.origin == game::Origin::Fill)
            v.session.combat().script_health(c.id, 0);
    v.go(camp.x + 2, camp.y);
    const uint64_t fills = v.fills();
    v.go(camp.x, camp.y);
    check(v.fills() > fills && !v.foes(camp.x, camp.y).empty(), "killed to the last before the first leaving: filled");
}
