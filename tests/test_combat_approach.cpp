// How the hero gets to the foe he was sent at (docs/module-combat.md "Herankommen").
#include <string>

#include "assets/vfs.h"
#include "check.h"
#include "game/arts.h"
#include "game/combat.h"
#include "game/game.h"
#include "game/hero_character.h"
#include "game/session.h"

using namespace sacred;
using sacred::test::check;

// The Dwarf before the shut door of cave 6.2: from 4499,567 the way to the Wargh leads past 4500,568, from there it
// leads back past 4499,567. Every order to walk is a new search, so he turned round for ever (SAC-7761).
SACRED_TEST_DATA(combat_hero_gets_round_a_corner) {
    const Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 8;
    cfg.exe_path_search = true;
    cfg.sector_functions = false;
    game::GameSession s(vfs, cfg);
    s.load_all();
    for (game::Creature& c : s.population().creatures()) c.gone = true;
    s.population().compact();
    game::Creature wargh;
    wargh.type = 574;
    wargh.hostile = true;
    wargh.scripted = true;  // he sleeps on
    wargh.x = wargh.home_x = game::cell_center_units(4506);
    wargh.y = wargh.home_y = game::cell_center_units(575);
    const uint32_t foe = s.population().add_creature(wargh).id;

    using Phase = game::HeroFight::Phase;
    game::HeroArts& arts = s.combat().arts();
    constexpr double kStep = 1.0 / 60;
    const auto runs_until = [&](double seconds, const auto& end) {
        for (int i = 0; i < int(seconds / kStep) && !end(); ++i) {
            s.game().update(kStep);
            s.combat().update(kStep);
        }
        return end();
    };
    const auto idle = [&] { return s.combat().hero().phase == Phase::Idle && !arts.busy(); };
    // From 60 places across both cells, at every point of the world tick.
    const auto count = [&](const auto& order, const auto& struck) {
        int n = 0;
        for (int i = 0; i < 60; ++i) {
            s.combat().cancel();
            runs_until(10, idle);
            for (auto& art : s.character().mutable_arts()) art.remaining = 0;
            s.combat().ensure(foe)->health = 1000000;
            s.game().place_hero({4500, 568, 0});
            game::Hero h = s.game().hero();
            h.x = h.walk_x = 241468.0 + i;
            h.y = h.walk_y = 30455.0 + i * 1.1;
            h.tick = i % 6 / 60.0;
            s.game().restore(h, s.game().building_states());
            n += order() && runs_until(15, struck);
        }
        return n;
    };
    const int blows =
        count([&] { return s.combat().attack(foe); }, [&] { return s.combat().hero().phase == Phase::Strike; });
    check(blows == 60, "he strikes within 15 s from " + std::to_string(blows) + " of 60 places");
    constexpr uint16_t kHardHit = 1080;
    const int hits = count([&] { return arts.make(kHardHit, foe, wargh.x, wargh.y, 0) == game::ArtOrder::Walking; },
                           [&] { return arts.playing(); });
    check(hits == 60, "his combat art starts within 15 s from " + std::to_string(hits) + " of 60 places");
}
