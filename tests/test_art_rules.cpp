// Rules that hold for every combat art (docs/combat/kampfkuenste.md "Ablauf", "Battle cries", "Saving").
#include <set>

#include "art_fixture.h"
#include "game/savegame.h"
#include "gamedata/sound_bank.h"

namespace {

enum class Click : uint8_t { None, Attack };

double to(ArtFixture& f, uint32_t id) {
    const game::Creature* c = f.creature(id);
    return c ? std::hypot(c->x - f.hero().x, c->y - f.hero().y) : -1;
}

// Sounds of the battle cries since the last call.
std::vector<uint16_t> cries(ArtFixture& f) {
    std::vector<uint16_t> out;
    for (const game::CombatEvent& e : f.combat().take_events())
        if (e.kind == game::CombatEvent::Kind::Cry) out.push_back(e.sound);
    return out;
}

// Runs until the art is made or gone.
void settle(ArtFixture& f) {
    for (double d = 0; d < 15 && f.arts().busy(); d += kDt) f.run(kDt);
}

// A goblin that stands where it is: its own walk would blur the distances.
uint32_t still_goblin(ArtFixture& f, int cells) {
    const uint32_t gob = f.goblin(cells);
    if (gob) f.arts().apply_remote_effect(gob, int(game::Combat::ArtEffect::Kind::Calm), 600, 0, 0);
    return gob;
}

}  // namespace

// 0x4FD0F0, 0x4FDB8A: from too close the hero walks backwards to the art's distance, facing the target, then makes it.
SACRED_TEST_DATA(combat_arts_step_back) {
    ArtFixture f(game_dir, 1);
    f.arts().learn_all();
    const uint32_t gob = still_goblin(f, 1);
    check(gob != 0, "a goblin beside her");
    f.s->game().move_hero(f.creature(gob)->x - 20, f.creature(gob)->y);
    const double reach = f.combat().reach_to(gob), before = to(f, gob);
    check(before < reach - 35, "too close: " + num(before) + " of " + num(reach));
    cries(f);
    const game::ArtOrder o = f.arts().make(1070, gob, 0, 0, 0);
    check(o == game::ArtOrder::Walking && !f.arts().playing(), "she steps back first");
    f.run(0.05);
    const game::Creature* c = f.creature(gob);
    check(f.hero().dir_x * (c->x - f.hero().x) + f.hero().dir_y * (c->y - f.hero().y) > 0, "facing the goblin");
    for (double d = 0; d < 3 && !f.arts().playing(); d += kDt) f.run(kDt);
    check(f.arts().playing() && to(f, gob) >= reach - 40, "made from " + num(to(f, gob)) + " of " + num(reach));
    check(cries(f).empty(), "no battle cry after the step");
    settle(f);
    check(f.arts().strikes() == 1, "it strikes");
}

// 0x6828E0, 0x6835F4: the class's battle cry at the start of an art, one in three (Seraphim) or two (Gladiator).
SACRED_TEST_DATA(combat_arts_battle_cry) {
    for (const int hero_class : {1, 2}) {
        ArtFixture f(game_dir, hero_class);
        f.arts().learn_all();
        const uint16_t art = hero_class == 1 ? 17 : 1015, base = hero_class == 1 ? 16500 : 16390;
        int shouted = 0, wrong = 0;
        std::set<uint16_t> lines;
        constexpr int kTimes = 120;
        cries(f);
        for (int i = 0; i < kTimes; ++i) {
            again(f);
            f.recharge();
            f.arts().make(art, 0, f.hero().x, f.hero().y, 0);
            for (const uint16_t id : cries(f)) {
                ++shouted;
                wrong += id < base || id > base + 9 ? 1 : 0;
                lines.insert(id);
            }
        }
        const int want = hero_class == 1 ? kTimes / 3 : kTimes / 2;
        check(wrong == 0 && std::abs(shouted - want) < 15 && lines.size() >= 8,
              "class " + std::to_string(hero_class) + ": " + std::to_string(shouted) + " cries, " +
                  std::to_string(lines.size()) + " lines, " + std::to_string(wrong) + " of another class");
    }
}

// 0x52EE6B: a walk takes the action from an art, unless the art holds the hero; then the walk is lost.
SACRED_TEST_DATA(combat_arts_walk_click) {
    ArtFixture f(game_dir, 1);
    f.arts().learn_all();
    const uint32_t gob = still_goblin(f, 2);
    f.arts().make(1070, gob, 0, 0, 0);
    settle(f);  // the hero stands at the distance
    f.recharge();
    check(f.arts().make(1070, gob, 0, 0, 0) == game::ArtOrder::Started, "the hard hit starts");
    f.run(0.1);
    const int strikes = f.arts().strikes();
    check(f.s->game().walk_to(f.hero().x - 200, f.hero().y, 0), "a walk");
    f.run(0.1);
    check(!f.arts().busy() && f.arts().strikes() == strikes && f.hero().gait != game::Gait::Stand,
          "the walk cuts the art");
    f.run(2);

    f.recharge();
    check(f.arts().make(1019, 0, f.hero().x, f.hero().y, 0) == game::ArtOrder::Started, "1019 starts");
    f.run(0.1);
    const double x = f.hero().x, y = f.hero().y;
    f.s->game().walk_to(x - 200, y, 0);
    f.run(0.3);
    check(f.arts().busy() && f.hero().x == x && f.hero().y == y && f.hero().gait == game::Gait::Stand,
          "1019 holds her, the walk is lost");
    settle(f);
    f.run(0.5);
    check(f.hero().x == x && f.hero().y == y, "and is not taken later");
}

// The click after the act (+0x2B8 bit 8): the attack takes over at once; before it, or for a spell, it waits.
SACRED_TEST_DATA(combat_arts_click_after_act) {
    ArtFixture f(game_dir, 1);
    f.arts().learn_all();
    const uint32_t gob = still_goblin(f, 2);
    auto length = [&](uint16_t art, Click click) {
        again(f);
        const uint32_t g = still_goblin(f, 2);
        f.recharge();
        f.arts().make(art, g, 0, 0, 0);
        for (double d = 0; d < 5 && !f.arts().playing(); d += kDt) f.run(kDt);
        f.run(0.05);
        if (click == Click::Attack) f.combat().attack(g);
        double t = 0;
        for (; t < 15 && f.arts().busy(); t += kDt) f.run(kDt);
        return std::pair<double, int>(t, f.arts().strikes());  // strikes of this art alone
    };
    check(gob != 0, "a goblin");
    const auto hit = length(1070, Click::None), hit_click = length(1070, Click::Attack);
    check(hit_click.second == 1 && hit_click.first < hit.first - 0.1,
          "hard hit: struck once, over after " + num(hit_click.first) + " s instead of " + num(hit.first));
    const auto spell = length(13, Click::None), spell_click = length(13, Click::Attack);
    check(spell_click.second == 1 && std::fabs(spell_click.first - spell.first) < 0.05,
          "a spell plays to its end: " + num(spell_click.first) + " of " + num(spell.first));
}

// The original's save keeps the bar, the art in progress, the effects and the shots (0x602300, 0x5D94C0).
SACRED_TEST_DATA(combat_arts_saved) {
    ArtFixture f(game_dir, 1);
    f.arts().learn_all();
    check(game::put_art_in_slot(f.ch(), 0, 13) && game::put_art_in_slot(f.ch(), 2, 17), "arts on the bar");
    check(f.make(21, 0) == game::ArtOrder::Started, "an effect on her");   // Glaubensstärke
    check(f.make(17, 0) == game::ArtOrder::Started, "an area about her");  // Lichtklingen
    const uint32_t gob = still_goblin(f, 3);
    f.recharge();
    check(f.arts().make(13, gob, 0, 0, 0) == game::ArtOrder::Started, "a spell under way");
    f.run(0.1);
    const double effect = f.arts().effect_left(21), area = f.arts().effect_left(17);
    const float attack = f.ch().block().attack;
    check(effect > 0 && area > 0 && f.arts().strikes() == 0, "not cast yet");
    const std::vector<uint8_t> state = game::save_session(*f.s);

    f.arts().reset();
    f.ch().art_bar() = game::ArtBar();
    std::string err;
    check(game::load_session_state(*f.s, ByteView(state.data(), state.size()), &err), "load: " + err);
    const game::ArtBar& bar = f.ch().art_bar();
    check(bar.ids[0] == 13 && bar.ids[2] == 17 && bar.selected == 2 && bar.min_slots == 5, "the bar is back");
    check(f.arts().current() == 13 && std::fabs(f.arts().effect_left(21) - effect) < 0.001 &&
              std::fabs(f.arts().effect_left(17) - area) < 0.001 && f.ch().block().attack == attack,
          "cast, effect and area are back");
    settle(f);
    check(f.lost(gob) > 0, "the spell of before the save strikes");
}

// The taskbar's records in the hero's block of the original (inventory +0xC90, 20 bytes each).
SACRED_TEST_DATA(combat_arts_bar_of_the_original) {
    std::vector<uint8_t> v(12 + 0x400 + 12 * 256 + 10 * 12 + 204, 0);
    const size_t bars = 12 + 0x400 + 12 * 256 + 10 * 12;
    v[bars + 4] = 13;          // slot 0, human: spell 13
    v[bars + 20 + 4] = 99;     // slot 0, night
    v[bars + 40 * 2 + 4] = 1;  // slot 2: combo 1 = 0x201
    v[bars + 40 * 2 + 5] = 2;
    v[bars + 202] = 2;  // the selected art slot
    const sacred::HeroContainer c = sacred::parse_hero_container(ByteView(v.data(), v.size()));
    check(c.art_slots[0] == 13 && c.art_slots[1] == 0 && c.art_slots[2] == 0x201 && c.art_selected == 2,
          "bar of the original");
    check(c.night_art_slots[0] == 99 && c.night_art_slots[2] == 0, "the night row of the original");
    ArtFixture f(game_dir, 1);
    const game::ArtBar& bar = f.ch().art_bar();
    check(game::find_art(f.ch(), bar.ids[0]) != nullptr, "the Seraphim's template: " + std::to_string(bar.ids[0]));
}

// The ids of the cries (name table of the exe, 0x964870) all have a clip in sound.pak.
SACRED_TEST_DATA(combat_arts_cry_clips) {
    const Vfs vfs(game_dir, "");
    SoundBank bank(vfs);
    std::string missing;
    for (const int first : {16350, 16390, 16430, 16466, 16496, 16536, 16500, 16540, 20300, 21546, 21578, 2098}) {
        const int count = first == 16466 || first == 16496 ? 4 : first == 16536 ? 2 : first == 2098 ? 7 : 10;
        for (int id = first; id < first + count; ++id)
            if (!bank.clip(uint32_t(id))) missing += " " + std::to_string(id);
    }
    check(missing.empty(), "every cry has a clip" + missing);
}
