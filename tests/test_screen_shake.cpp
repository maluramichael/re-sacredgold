// Quake and jolt of the screen (game/screen_shake.h) and who sends them, docs/game/licht-wetter-partikel.md.
#include <cmath>
#include <cstdlib>

#include "art_fixture.h"
#include "game/creature_spells.h"
#include "game/heavy_steps.h"
#include "game/screen_shake.h"

namespace {

bool is(float a, double b) {
    return std::fabs(double(a) - b) < 1e-3;
}

// The strongest quake and jolt while the game runs; nothing falls meanwhile, only the shell lets it.
struct Most {
    float quake = 0, jolt = 0;
};
Most shaken(ArtFixture& f, double seconds) {
    Most m;
    for (long i = 0, n = std::lround(seconds / kDt); i < n; ++i) {
        f.s->shake().update(1000);
        f.run(kDt);
        m.quake = (std::max)(m.quake, f.s->shake().quake_pixels());
        m.jolt = (std::max)(m.jolt, f.s->shake().jolt_pixels());
    }
    return m;
}

Most shaken_by(ArtFixture& f, int art, uint32_t target, double seconds = 5) {
    f.recharge();
    const game::Creature* t = target ? f.creature(target) : nullptr;
    const double x = t ? t->x : f.hero().x + 80, y = t ? t->y : f.hero().y;
    check(started(f.arts().make(uint16_t(art), target, x, y, 0)), "art " + std::to_string(art) + " starts");
    return shaken(f, seconds);
}

void shakes(const Most& m, double quake, const std::string& who) {
    check(is(m.quake, quake / 3) && m.jolt == 0, who + ": quake " + std::to_string(m.quake * 3));
}

}  // namespace

SACRED_TEST(screen_shake_decay) {
    game::ScreenShake s;
    s.quake(45, "test");
    check(is(s.quake_pixels(), 15), "a third of the value in pixels");
    s.update(0.5);
    check(is(s.quake_pixels(), 10), "the quake falls by 10 a second");
    s.quake(21, "test");
    check(is(s.quake_pixels(), 7), "a new quake replaces a stronger one");
    s.update(0.8);
    const game::ScreenShake::Offset still = s.offset();
    check(s.quake_pixels() == 0 && still.x == 0 && still.y == 0, "over");
    s.jolt(18, "test");
    s.update(0.1);
    check(is(s.jolt_pixels(), 2), "the jolt falls by 40 a second");
    s.update(0.1);
    check(s.jolt_pixels() == 0, "the jolt is over");
    s.quake(250, "test");
    check(is(s.quake_pixels(), 100.0 / 3), "values end at 100");
    s.end_quake();
    check(s.quake_pixels() == 0, "another sector ends it");
}

SACRED_TEST(screen_shake_offset) {
    game::ScreenShake s;
    s.quake(45, "test");
    int least = 0, most = 0;
    for (int i = 0; i < 500; ++i) {
        const game::ScreenShake::Offset o = s.offset();
        least = (std::min)({least, o.x, o.y});
        most = (std::max)({most, o.x, o.y});
    }
    check(least < -12 && least >= -15 && most > 12 && most <= 15, "the quake goes every way within 15 pixels");
    s.jolt(18, "test");
    bool down = true, sideways = false;
    for (int i = 0; i < 50; ++i) {
        const game::ScreenShake::Offset o = s.offset();
        down = down && o.y == 6;
        sideways = sideways || o.x != 0;
    }
    check(down && sideways, "the jolt takes the place of the quake's y");
}

SACRED_TEST(screen_shake_rumble) {
    game::ScreenShake s;
    check(!s.take_rumble(), "no rumble without a quake");
    s.jolt(18, "test");
    check(!s.take_rumble(), "a jolt is silent");
    int n = 0;
    for (int i = 0; i < 100; ++i) {  // 1 s
        s.quake(30, "test");
        n += s.take_rumble() ? 1 : 0;
        s.update(0.01);
    }
    check(n >= 3 && n <= 10, "a rumble every 0.1 to 0.35 s, " + std::to_string(n));
    s.update(1);
    s.set_enabled(false);
    s.quake(45, "test");
    s.jolt(18, "test");
    check(s.quake_pixels() == 0 && s.jolt_pixels() == 0 && !s.take_rumble(), "switched off: no shake, no rumble");
}

SACRED_TEST(screen_shake_steps_passed) {
    check(game::motion_passed(0.1, 0.2, 0.18) && !game::motion_passed(0.2, 0.3, 0.18), "a foot within the frame");
    check(game::motion_passed(0.9, 0.1, 0.05) && game::motion_passed(0.6, 0.1, 0.67) &&
              !game::motion_passed(0.9, 0.1, 0.5),
          "over the end of the loop");
}

SACRED_TEST_DATA(screen_shake_gladiator) {
    ArtFixture f(game_dir, 2);
    f.arts().learn_all();
    shakes(shaken_by(f, 1003, f.goblin(3)), 45, "jump 1003");
}

SACRED_TEST_DATA(screen_shake_mage) {
    ArtFixture f(game_dir, 3);
    f.arts().learn_all();
    shakes(shaken_by(f, 26, 0), 30, "meteors 26");
}

SACRED_TEST_DATA(screen_shake_dark_elf) {
    ArtFixture f(game_dir, 4);
    f.arts().learn_all();
    shakes(shaken_by(f, 1049, 0), 21, "bomb trap 1049");
}

SACRED_TEST_DATA(screen_shake_vampiress) {
    ArtFixture f(game_dir, 6);
    f.arts().learn_all();
    shakes(shaken_by(f, 1022, 0), 0, "night form 1022");
    shakes(shaken_by(f, 1032, f.goblin(3)), 45, "claw jump 1032");
}

SACRED_TEST_DATA(screen_shake_dwarf) {
    ArtFixture f(game_dir, 8);
    f.arts().learn_all();
    shakes(shaken_by(f, 1086, 0), 24, "mortar 1086");
    again(f);
    f.recharge();
    check(started(f.arts().make(56, 0, f.hero().x, f.hero().y, 0)), "mines 56");
    shakes(shaken(f, 5), 0, "mines nobody steps on");
    shakes(shaken(f, 45), 21, "mines at the end of their time");
}

SACRED_TEST_DATA(screen_shake_daemon) {
    const bool sync_sectors = false, underworld = true;
    ArtFixture f(game_dir, 9, sync_sectors, underworld);
    f.arts().learn_all();
    shakes(shaken_by(f, 1094, 0), 0, "flight 1094");
    shakes(shaken_by(f, 1091, f.goblin(5)), 30, "1091: the blast right after the landing");
    again(f);
    shakes(shaken_by(f, 1099, 0), 0, "poison form 1099");
    shakes(shaken_by(f, 1101, 0), 30, "poison ring 1101");
}

SACRED_TEST_DATA(screen_shake_creatures) {
    ArtFixture f(game_dir, 1);
    const auto cast = [&](int spell) {
        const uint32_t id = f.goblin(6, 0, 94);  // a big demon whose steps do not jolt
        f.combat().spells().start(*f.creature(id), *f.combat().ensure(id), spell, {f.hero().x, f.hero().y});
        const Most m = shaken(f, 6);
        f.clear();
        return m;
    };
    shakes({cast(26).quake, 0}, 30, "a creature's meteors");
    shakes({cast(1049).quake, 0}, 21, "a creature's bomb trap");
    check(is(cast(50).jolt, 6), "the big demon's fire spell jolts by 6");
}

SACRED_TEST_DATA(screen_shake_big_demon_steps) {
    ArtFixture f(game_dir, 1);
    const uint32_t id = f.goblin(4, 0, game::HeavySteps::kBigDemon);
    game::Creature* c = f.creature(id);
    c->hostile = false;
    game::HeavySteps steps;
    const auto walk = [&](int type) {
        c->type = type;
        c->stride = game::Stride::Walk;
        c->way = {{c->x + 5000, c->y}};
        c->next = 0;
        c->clip_time = 0;
        const double loop = f.combat().timing(type, game::FightMotion::Walk, 0, 0).duration;
        int n = 0;
        for (int i = 0; i < 200; ++i) {  // two loops
            f.s->shake().update(1000);
            steps.update(*f.s);
            n += f.s->shake().jolt_pixels() > 0 ? 1 : 0;
            c->clip_time += loop / 100;
        }
        return n;
    };
    const int demon = walk(game::HeavySteps::kBigDemon);
    check(demon == 4, "two feet in each of two loops, " + std::to_string(demon));
    check(walk(76) == 0, "a goblin's steps do not jolt");
}
