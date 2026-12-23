// Combos (engine/game/arts_combos.cpp, docs/combat/kampfkuenste.md "Combos").
#include "art_fixture.h"
#include "game/savegame.h"
#include "rules/item_rules.h"

namespace {

using Steps = std::array<game::ComboStep, 4>;

// Puts combo 0 on the first bar slot, ready, and triggers it with the right button on the creature.
game::ArtOrder trigger(ArtFixture& f, const Steps& steps, uint32_t target) {
    f.arts().reset();
    f.recharge();
    game::set_combo(f.ch(), 0, steps);
    f.ch().refill_combos();
    game::fill_art_bar(f.ch());
    game::put_art_in_slot(f.ch(), 0, kComboId);
    const game::Creature* t = f.creature(target);
    return f.arts().order(target, t ? t->x : f.hero().x + 80, t ? t->y : f.hero().y, 0);
}

// Runs until the combo and its last art are over; the arts in the order in which they were made.
std::vector<int> played(ArtFixture& f) {
    std::vector<int> seen;
    for (double d = 0; d < 30 && (f.arts().combo_running() || f.arts().busy()); d += kDt) {
        const int id = f.arts().current();
        if (id && (seen.empty() || seen.back() != id)) seen.push_back(id);
        f.run(kDt);
    }
    return seen;
}

std::string list(const std::vector<int>& ids) {
    std::string s;
    for (const int id : ids) s += " " + std::to_string(id);
    return s;
}

void check_wait(ArtFixture& f) {
    // Time 1 + the steps' times at their levels, speed 1 + the mean of their attributes (0x5813D0, 0x562730).
    game::set_combo(f.ch(), 0, Steps{{{1070, 3}, {18, 2}, {15, 1}, {}}});
    const HeroCombo& c = f.ch().combos()[0];
    check(c.wait == 80 && c.done == 0 && std::fabs(c.wait / rules::combo_speed({37, 37, 37}) - 58.4) < 0.05,
          "14 + 33 + 32 s: time " + num(c.wait) + ", 58.4 s at speed 1.37");
    game::fill_art_bar(f.ch());
    game::put_art_in_slot(f.ch(), 0, kComboId);
    check(f.arts().order(0, f.hero().x, f.hero().y, 0) == game::ArtOrder::Recharging, "a new combo waits");
    f.run(1);
    const rules::CombatBlock& b = f.ch().block();
    const float speed = rules::combo_speed(
        {b.attributes[rules::kPhysRegen], b.attributes[rules::kMagRegen], b.attributes[rules::kMagRegen]});
    check(std::fabs(c.speed - speed) < 1e-4 && c.done > 0, "speed " + num(c.speed) + " of " + num(speed));
    const double need = (c.wait - c.done) / c.speed;
    f.run(need - 1);
    check(c.done < c.wait, "not ready shortly before " + num(need) + " s");
    f.run(2);
    check(c.done >= c.wait, "ready after " + num(need) + " s");
}

void check_order(ArtFixture& f) {
    // The steps in their order; the uses go to the combos, the single arts stay ready.
    const uint32_t gob = f.goblin(2);
    check(gob != 0, "goblin placed");
    game::set_combo(f.ch(), 1, Steps{{{1071, 4}, {1071, 4}, {1071, 4}, {1071, 4}}});
    const Steps three{{{1070, 1}, {1071, 1}, {1072, 1}, {}}};
    const game::ArtOrder o = trigger(f, three, gob);
    check(started(o) && f.arts().combo_running(), std::string("the combo starts: ") + game::art_order_name(o));
    const HeroCombo& other = f.ch().combos()[1];
    const float full = other.wait;
    check(f.arts().order(gob, 0, 0, 0) == game::ArtOrder::Busy &&
              f.arts().make(1070, gob, 0, 0, 0) == game::ArtOrder::Busy,
          "orders are dropped while it runs");
    const std::vector<int> seen = played(f);
    check(seen == std::vector<int>({1070, 1071, 1072}), "steps in order:" + list(seen));
    check(f.lost(gob) > 0, "the steps strike");
    check(f.remaining(1070) == 0 && f.remaining(1071) == 0 && f.remaining(1072) == 0,
          "the single arts did not start to regenerate");
    float used = 0;
    for (const int id : {1070, 1071, 1072}) used += game::find_art(f.ch(), uint16_t(id))->regeneration;
    check(f.ch().combos()[0].done < f.ch().combos()[0].wait, "the combo that ran starts over");
    check(other.done < full - used + 15 && other.done > full - used - 1,
          "the other combos lose the arts' times: " + num(full - other.done) + " of " + num(used));
    f.make(1070, gob);
    check(f.remaining(1070) > 0, "an art alone regenerates again once the hero was idle");
}

void check_after_kill(ArtFixture& f) {
    const Steps three{{{1070, 1}, {1071, 1}, {1072, 1}, {}}};
    // After a kill the next step takes another creature.
    f.home();
    f.clear();
    const uint32_t weak = f.goblin(2), next = f.goblin(2, 1);
    f.combat().ensure(weak)->health = 1;
    game::ArtOrder o = trigger(f, Steps{{{1070, 1}, {1070, 1}, {}, {}}}, weak);
    std::vector<int> seen = played(f);
    check(started(o) && f.lost(next) > 0, "the second step strikes the other goblin");

    // None left: the combo ends and no step is given.
    f.home();
    f.clear();
    const uint32_t lone = f.goblin(2);
    f.combat().ensure(lone)->health = 1;
    o = trigger(f, three, lone);
    seen = played(f);
    check(started(o) && !f.arts().combo_running() && seen == std::vector<int>({1070}),
          "without a target the combo ends:" + list(seen));
}

void check_passed_steps(ArtFixture& f) {
    f.home();
    f.clear();
    const uint32_t tough = f.goblin(2);
    trigger(f, Steps{{{1070, 1}, {}, {1072, 1}, {}}}, tough);
    std::vector<int> seen = played(f);
    check(seen == std::vector<int>({1070, 1072}), "an empty step passes:" + list(seen));
    trigger(f, Steps{{{1070, 1}, {1059, 1}, {1072, 1}, {}}}, tough);
    seen = played(f);
    check(seen == std::vector<int>({1070, 1072}), "a refused step passes:" + list(seen));
    const game::ArtOrder o = trigger(f, Steps{{{}, {1070, 1}, {}, {}}}, tough);
    check(o == game::ArtOrder::Refused && !f.arts().combo_running(), "an empty first step ends the combo");

    const Steps three{{{1070, 1}, {1071, 1}, {1072, 1}, {}}};
    trigger(f, three, tough);
    for (int i = 0; i < 100 && !f.arts().playing(); ++i) f.run(kDt);
    f.arts().cancel_order();  // a left click
    seen = played(f);
    check(seen == std::vector<int>({1070}), "a walking click ends the combo:" + list(seen));
}

void check_potion_and_save(ArtFixture& f, const std::string& game_dir) {
    // Yellow potions.
    check(rules::is_combo_potion(5141) && rules::is_combo_potion(5172) && !rules::is_combo_potion(5064) &&
              !rules::is_combo_potion(5171),
          "the yellow potions that fill");
    f.ch().refill_combos();
    check(f.ch().combos()[0].done == f.ch().combos()[0].wait && f.ch().combos()[1].done == f.ch().combos()[1].wait,
          "a yellow potion fills");

    // Save and load.
    f.ch().mutable_combos()[1].done = 12.5f;
    const HeroCombos before = f.ch().combos();
    const std::vector<uint8_t> buf = game::save_session(*f.s);
    ArtFixture g(game_dir, 1);
    std::string err;
    const bool loaded = game::load_session_state(*g.s, ByteView(buf.data(), buf.size()), &err);
    bool same = loaded;
    for (size_t k = 0; k < before.size(); ++k) {
        const HeroCombo &x = before[k], &y = g.ch().combos()[k];
        for (int i = 0; i < 4; ++i) same = same && x.arts[i] == y.arts[i] && x.levels[i] == y.levels[i];
        same = same && x.wait == y.wait && x.speed == y.speed && x.done == y.done;
    }
    check(same, "combos in the save game " + err);
}

}  // namespace

SACRED_TEST_DATA(combat_combos) {
    ArtFixture f(game_dir, 1);
    f.arts().learn_all();
    check_wait(f);
    check_order(f);
    check_after_kill(f);
    check_passed_steps(f);
    check_potion_and_save(f, game_dir);
}
