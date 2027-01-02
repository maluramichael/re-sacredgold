// The undead that rise again (rules/second_life.h, game/combat_second_life.cpp): who stands up, how a blow lowers the
// chance, that the first death pays nothing and the second all, and that a save in between keeps it.
#include <cmath>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "core/bytes.h"
#include "game/combat.h"
#include "game/hero_character.h"
#include "game/savegame.h"
#include "game/session.h"
#include "rules/second_life.h"
#include "script/interpreter.h"

using namespace sacred;
using rules::FireRoll;
using sacred::test::check;

namespace {

constexpr double kDt = 1.0 / 60.0;
constexpr int32_t kMagicSkeleton = 48, kWarrior = 32, kPlainUndead = 64;
constexpr int kSetOnKill = 135;

int rising(int32_t type, const rules::LastBlow& blow, int rolls = 20000) {
    rules::Random r(7);
    int n = 0;
    for (int i = 0; i < rolls; ++i) n += rules::roll_next_body(r, type, blow) != 0 ? 1 : 0;
    return n * 1000 / rolls;
}

struct Fixture {
    Vfs vfs;
    std::unique_ptr<game::GameSession> s;
    explicit Fixture(const std::string& dir) : vfs(dir, "") {
        game::SessionConfig cfg;
        cfg.hero.hero_class = 1;
        cfg.seed = 9339;
        s = std::make_unique<game::GameSession>(vfs, cfg);
        s->load_all();
        s->game().place_hero(game::CellPos{3237, 2527, 0});
        s->combat().set_hero_protected(true);
        s->combat().set_cheat_kill(true);
        for (game::Creature& c : s->population().creatures())
            if (std::hypot(c.x - s->game().hero().x, c.y - s->game().hero().y) < 1500) c.gone = true;
        s->population().compact();
    }
    game::Combat& combat() const { return s->combat(); }
    void run(double seconds) const {
        for (long i = 0, n = std::lround(seconds / kDt); i < n; ++i) s->update(kDt);
    }
    uint32_t spawn(int32_t type) const {
        const game::Hero& h = s->game().hero();
        for (const int dx : {2, -2, 3, -3, 4, -4}) {
            if (!s->terrain().walkable(h.cell_x() + dx, h.cell_y(), 0)) continue;
            game::Creature c;
            c.type = type;
            c.hostile = true;
            c.flags = 1;
            c.flags_set = true;
            c.origin = game::Origin::Script;
            c.x = c.home_x = game::cell_center_units(h.cell_x() + dx);
            c.y = c.home_y = h.y;
            c.floor = c.home_floor = 0;
            const uint32_t id = s->population().add_creature(c).id;
            combat().ensure(id);
            return id;
        }
        return 0;
    }
    bool down(uint32_t id) const {
        const game::CreatureFight* f = combat().fight(id);
        return !f || f->phase == game::CreatureFight::Phase::Dying || f->phase == game::CreatureFight::Phase::Dead;
    }
    void kill(uint32_t id) const {
        combat().attack_until_dead(id);
        for (int i = 0; i < 30 * 60 && !down(id); ++i) s->update(kDt);
    }
    // SetOnKill: 02 type, 0B number, 05 function.
    void count(int32_t type, int32_t number) const {
        std::vector<uint8_t> b{uint8_t(kSetOnKill), 0, 0, 0};
        const auto num = [&b](uint8_t tag, int32_t v) {
            b.push_back(tag);
            for (int i = 0; i < 4; ++i) b.push_back(uint8_t(uint32_t(v) >> (8 * i)));
        };
        num(0x02, type);
        num(0x0B, number);
        for (const char c : {'\x05', 't', 'o', 't', '1', '\0'}) b.push_back(uint8_t(c));
        b[2] = uint8_t(b.size());
        s->interpreter().run_stream(ByteView(b.data(), b.size()), script::CallContext());
    }
    int left() const {
        const auto& list = s->host().item_scripts().on_kill;
        return list.empty() ? 0 : list[0].left;
    }
};

}  // namespace

// The warrior changes his body with every rising until he is 115.
SACRED_TEST(second_life_bodies) {
    const rules::LastBlow blow{rules::Difficulty::Bronze, false, 0, 100};
    rules::Random r(11);
    const auto bodies = [&](int32_t type) {
        std::set<int32_t> out;
        for (int i = 0; i < 400; ++i) out.insert(rules::roll_next_body(r, type, blow));
        out.erase(0);
        return out;
    };
    check(bodies(kWarrior) == std::set<int32_t>{112, 113, 116}, "32 goes on as 112, 113 or 116");
    check(bodies(112) == std::set<int32_t>{114, 117}, "112 as 114 or 117");
    check(bodies(113) == std::set<int32_t>{114} && bodies(116) == std::set<int32_t>{117}, "113 as 114, 116 as 117");
    check(bodies(114) == std::set<int32_t>{115} && bodies(117) == std::set<int32_t>{115}, "114 and 117 as 115");
    check(bodies(115).empty(), "115 is the last");
}

SACRED_TEST(second_life_rule) {
    rules::LastBlow blow;
    blow.damage = 100;
    check(rules::second_life_chance(blow, FireRoll::Missed) == 90 &&
              rules::second_life_chance(blow, FireRoll::Burnt) == 45,
          "90, burnt 45");
    blow.art = true;
    check(rules::second_life_chance(blow, FireRoll::Missed) == 45 &&
              rules::second_life_chance(blow, FireRoll::Burnt) == 22,
          "art 45, 22");
    blow.bonus_undead = true;
    check(rules::second_life_chance(blow, FireRoll::Burnt) == 11, "a bonus against undead halves too");
    blow.purple_potion = true;
    check(rules::second_life_chance(blow, FireRoll::Missed) == 0, "none under the purple potion");
    blow = rules::LastBlow();
    blow.damage = 100;
    blow.set1 = 6;
    check(rules::second_life_chance(blow, FireRoll::Missed) == 63, "six pieces of set 1 on Bronze");
    blow.set1 = 5;
    check(rules::second_life_chance(blow, FireRoll::Missed) == 90, "five are not enough");

    for (const int32_t type : {48, 80, 81, 142, 143}) {
        const int n = rising(type, blow);
        check(n > 875 && n < 907, "90 of 101 rise: " + std::to_string(n));
    }
    check(rising(kPlainUndead, blow) == 0 && rising(115, blow) == 0, "other undead die for good");
    blow.fire = 101;
    const int burnt = rising(kMagicSkeleton, blow);
    check(burnt > 425 && burnt < 466, "a blow of fire only: " + std::to_string(burnt));
    blow.fire = 0;
    blow.exorcism = 100;
    check(rising(kMagicSkeleton, blow) == 0, "exorcism kills for good");

    rules::Random r(3);
    bool half = false, third = false, quarter = false;
    for (int i = 0; i < 60; ++i) {
        const int h = rules::second_life_health(r, 120);
        half |= h == 60, third |= h == 40, quarter |= h == 30;
        check(h == 60 || h == 40 || h == 30, "a half, a third or a quarter");
    }
    check(half && third && quarter, "all three occur");
    check(rules::second_life_health(r, 1) == 1, "never without health");
}

// The first skeleton of a few that falls to rise, lying on the ground.
SACRED_TEST_DATA(second_life_rises_once) {
    const Fixture f(game_dir);
    const game::Combat& cb = f.combat();
    f.count(kMagicSkeleton, 50);
    uint32_t id = 0;
    int left = 0;
    uint32_t xp = 0;
    uint64_t kills = 0, drops = 0;
    for (int i = 0; i < 12 && !id; ++i) {
        left = f.left();
        xp = f.s->character().experience();
        kills = cb.stats().kills;
        drops = cb.stats().drops;
        const uint32_t one = f.spawn(kMagicSkeleton);
        check(one != 0, "a magic skeleton beside the hero");
        f.kill(one);
        check(f.down(one), "it falls");
        if (cb.fight(one)->second_life == game::SecondLife::Pending) id = one;
    }
    check(id != 0, "one of twelve falls to rise");
    if (!id) return;
    check(f.s->character().experience() == xp && f.left() == left && cb.stats().kills == kills &&
              cb.stats().drops == drops,
          "the first death gives no experience, no loot and no count");
    f.run(3.0);
    check(f.down(id), "after 3 s it still lies there");

    // A save in between: it rises in the loaded game as well, and knows that it has.
    const std::vector<uint8_t> lying = game::save_session(*f.s);
    std::string error;
    check(game::load_session_state(*f.s, ByteView(lying.data(), lying.size()), &error), "loaded: " + error);
    check(f.down(id), "it lies there after loading");
    f.run(2.0);
    const game::CreatureFight* up = cb.fight(id);
    check(!f.down(id) && up->second_life == game::SecondLife::Used, "it stands up after about 4 s");
    const int full = up->block.max_health;
    check(up->health >= full / 4 && up->health <= full / 2 + full / 10, "with a half, a third or a quarter");
    const std::vector<uint8_t> risen = game::save_session(*f.s);
    check(game::load_session_state(*f.s, ByteView(risen.data(), risen.size()), &error), "loaded again: " + error);
    check(!f.down(id) && cb.fight(id)->second_life == game::SecondLife::Used, "the used life is saved");

    f.kill(id);
    check(f.down(id) && f.s->character().experience() > xp && f.left() == left - 1 && cb.stats().kills == kills + 1,
          "the second death gives experience and counts");
    f.run(6.0);
    check(f.down(id), "and it stays down");
}

// The other undead die once, and their death counts for SetOnKill.
SACRED_TEST_DATA(second_life_others_count_at_once) {
    const Fixture f(game_dir);
    f.count(kPlainUndead, 2);
    const uint32_t id = f.spawn(kPlainUndead);
    check(id != 0, "an undead that does not rise");
    const uint32_t xp = f.s->character().experience();
    f.kill(id);
    check(f.down(id) && f.left() == 1 && f.s->character().experience() > xp, "counted and paid at the first death");
    f.run(6.0);
    check(f.down(id), "it stays down");
}
