// The potions (rules/potions.h, game/hero_potions.h, hud/hud_potions.cpp): effect, time and use of each kind.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "core/bytes.h"
#include "game/combat.h"
#include "game/hero_character.h"
#include "game/hero_potions.h"
#include "game/savegame.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "hud/hud.h"
#include "rules/potions.h"
#include "ui/font.h"
#include "ui/ui.h"

using namespace sacred;
using sacred::test::check;

namespace {

const GameData& game_data(const std::string& game_dir) {
    static std::unique_ptr<GameData> g;
    if (!g) {
        const Vfs vfs(game_dir, "");
        g = std::make_unique<GameData>(GameData::load(vfs));
    }
    return *g;
}

struct Belt {
    game::HeroCharacter hero;
    FontCache fonts;
    Ui ui{fonts};
    hud::Hud h;
    UiScale scale = make_ui_scale(1280, 720);
    explicit Belt(const GameData& g) : hero(g, 1) {
        ui.begin(nullptr, scale, UiInput());
        const std::vector<rules::GridItem> all = hero.inventory().backpack().items();
        for (const rules::GridItem& i : all) hero.inventory().remove(i.object_id);
    }
    void click(const std::string& target) { press(target, &hud::HudInput::left_pressed); }
    void right_click(const std::string& target) { press(target, &hud::HudInput::right_pressed); }
    size_t count() const { return hero.inventory().backpack().items().size(); }

private:
    void press(const std::string& target, bool hud::HudInput::* button) {
        hud::HudInput in;
        hud::Hud::target(target, scale, hero.hero_class(), hero.level(), in.mouse_x, in.mouse_y);
        in.*button = true;
        h.frame(ui, in, hero, 720);
    }
};

constexpr double kDt = 1.0 / 60.0;
constexpr int32_t kMagicSkeleton = 48;  // stands up again after nine of ten blows

struct Field {
    Vfs vfs;
    std::unique_ptr<game::GameSession> s;
    explicit Field(const std::string& dir) : vfs(dir, "") {
        game::SessionConfig cfg;
        cfg.hero.hero_class = 1;
        cfg.seed = 9342;
        s = std::make_unique<game::GameSession>(vfs, cfg);
        s->load_all();
        s->game().place_hero(game::CellPos{3237, 2527, 0});
        s->combat().set_hero_protected(true);
        s->combat().set_cheat_kill(true);
        for (game::Creature& c : s->population().creatures())
            if (std::hypot(c.x - s->game().hero().x, c.y - s->game().hero().y) < 1500) c.gone = true;
        s->population().compact();
    }
    game::HeroCharacter& hero() const { return s->character(); }
    void run(double seconds) const {
        for (long i = 0, n = std::lround(seconds / kDt); i < n; ++i) s->update(kDt);
    }
    // The experience its first death pays, 0 when it will stand up again.
    uint32_t kill_skeleton() const {
        const game::Hero& h = s->game().hero();
        game::Creature c;
        c.type = kMagicSkeleton;
        c.hostile = true;
        c.flags = 1;
        c.flags_set = true;
        c.origin = game::Origin::Script;
        const int dx = s->terrain().walkable(h.cell_x() + 2, h.cell_y(), 0) ? 2 : -2;
        c.x = c.home_x = game::cell_center_units(h.cell_x() + dx);
        c.y = c.home_y = h.y;
        const uint32_t id = s->population().add_creature(c).id;
        s->combat().ensure(id);
        const uint32_t before = hero().experience();
        s->combat().attack_until_dead(id);
        const auto down = [&] {
            const game::CreatureFight* f = s->combat().fight(id);
            return !f || f->phase == game::CreatureFight::Phase::Dying || f->phase == game::CreatureFight::Phase::Dead;
        };
        for (int i = 0; i < 30 * 60 && !down(); ++i) s->update(kDt);
        check(down(), "the skeleton falls");
        const uint32_t paid = hero().experience() - before;
        for (game::Creature& k : s->population().creatures())
            if (k.id == id) k.gone = true;
        s->population().compact();
        return paid;
    }
};

rules::Poisoning poison(float value, double seconds) {
    rules::Poisoning p;
    p.value = value;
    p.seconds = seconds;
    return p;
}

}  // namespace

SACRED_TEST_DATA(potions_seconds) {
    const rules::Balance b(game_data(game_dir).balance);
    for (const auto& sizes : {std::vector<uint32_t>{5168, 5142, 5137}, {5169, 5143, 5138}}) {
        std::string niobium;
        for (const uint32_t type : sizes) {
            const rules::PotionKind kind = rules::potion_kind(type);
            check(rules::potion_seconds(b, kind, rules::Difficulty::Bronze) == 90, std::to_string(type) + ": 90 s");
            niobium += std::to_string(rules::potion_seconds(b, kind, rules::Difficulty::Niobium)) + " ";
        }
        check(niobium == "40 60 75 ", "on Niobium by size: " + niobium);
    }
    check(rules::potion_kind(5059).effect == rules::PotionEffect::None &&
              rules::potion_kind(5062).effect == rules::PotionEffect::None,
          "5059 and 5062 do nothing in the original either");
}

SACRED_TEST_DATA(potions_belt_uses_them) {
    Belt b(game_data(game_dir));
    for (const uint32_t type : {5137u, 5138u, 5139u, 5141u}) {
        check(b.hero.give_item(type) != 0, "type " + std::to_string(type) + " in the backpack");
        b.click("potion:" + std::to_string(rules::belt_kind(type) - 1));
        check(b.count() == 0, "type " + std::to_string(type) + " is used up");
    }
    const game::HeroPotions& p = b.hero.potions();
    check(p.against_undead == 90 && p.mentor == 90, "both work for 90 s");
    b.hero.potions().mentor = 200;
    b.hero.give_item(5138);
    b.click("potion:2");
    check(p.mentor == 200, "a shorter one does not shorten what is left");
    b.hero.give_item(5059);
    b.click("potion:2");
    check(b.count() == 1, "5059 has no effect and stays");
}

SACRED_TEST_DATA(potions_antidote) {
    Belt b(game_data(game_dir));
    rules::Poisoning& p = b.hero.potions().poison;
    const auto after = [&](uint32_t type) {
        p = poison(8, 10);
        b.hero.give_item(type);
        b.click("potion:3");
        check(b.count() == 0, "type " + std::to_string(type) + " is used up");
        return p.value;
    };
    check(after(5170) == 6 && p.seconds == 10, "the small one takes a quarter, the time stays");
    check(after(5144) == 4, "the medium one takes half");
    after(5139);
    check(!p.active() && p.value == 0, "the large one cures");
}

SACRED_TEST_DATA(potions_healing_choice) {
    Belt b(game_data(game_dir));
    b.hero.set_difficulty(rules::Difficulty::Niobium);  // 24, 40 and 60 percent
    const uint32_t large = b.hero.give_item(5140), medium = b.hero.give_item(5145), small = b.hero.give_item(5171);
    const auto choice = [&](int percent) {
        b.hero.set_health(b.hero.max_health() * percent / 100);
        return game::potion_to_drink(b.hero, 1);
    };
    check(choice(90) == small && choice(70) == medium && choice(50) == large, "the smallest that covers the loss");
    check(choice(10) == large, "none covers it: the first in the backpack");
    b.hero.inventory().remove(small);
    check(choice(90) == medium, "without the small one the medium one");
}

SACRED_TEST_DATA(potions_right_click) {
    Belt b(game_data(game_dir));
    b.h.set_inventory_open(/*on=*/true, &b.hero);
    b.hero.give_item(5138);
    b.right_click("cell:0:0");
    check(b.count() == 0 && b.hero.potions().mentor == 90, "a right click in the backpack drinks it");
    b.hero.set_health(b.hero.max_health());
    b.hero.give_item(5171);
    b.right_click("cell:0:0");
    check(b.count() == 1, "a healing potion at full health stays");
    b.hero.set_health(1);
    b.right_click("cell:0:0");
    check(b.count() == 0 && b.hero.health() > 1, "and heals when hurt");
}

SACRED_TEST_DATA(potions_against_undead) {
    const Field f(game_dir);
    int final_deaths = 0;
    for (int i = 0; i < 8; ++i) final_deaths += f.kill_skeleton() > 0 ? 1 : 0;
    check(final_deaths < 8, "without it some stand up again: " + std::to_string(8 - final_deaths));
    game::drink_potion(f.hero(), 5137);
    final_deaths = 0;
    for (int i = 0; i < 8; ++i) {
        f.hero().potions().against_undead = 90;
        final_deaths += f.kill_skeleton() > 0 ? 1 : 0;
    }
    check(final_deaths == 8, "under the potion every death is final: " + std::to_string(final_deaths));
}

SACRED_TEST_DATA(potions_mentor_experience) {
    const auto paid = [&](bool mentor) {
        const Field f(game_dir);
        f.hero().potions().against_undead = 90;
        if (mentor) game::drink_potion(f.hero(), 5138);
        return double(f.kill_skeleton());
    };
    const double plain = paid(false), taught = paid(true);
    check(plain > 0 && std::fabs(taught - 1.5 * plain) <= 1.5,
          "half the base on top: " + std::to_string(plain) + " to " + std::to_string(taught));
}

SACRED_TEST_DATA(potions_time_and_save) {
    const Field f(game_dir);
    game::HeroPotions& p = f.hero().potions();
    game::drink_potion(f.hero(), 5137);
    game::drink_potion(f.hero(), 5138);
    f.run(10);
    check(std::fabs(p.against_undead - 80) < 0.3 && std::fabs(p.mentor - 80) < 0.3, "80 s left after 10 s");

    f.s->combat().set_hero_protected(false);
    f.hero().set_health(f.hero().max_health());
    p.poison = poison(8, 30);
    const int before = f.hero().health();
    f.run(3);
    const int lost = before - f.hero().health();
    check(lost >= 15 && lost <= 27, "8 a second hurt: " + std::to_string(lost) + " in 3 s");

    const std::vector<uint8_t> buf = game::save_session(*f.s);
    const Field g(game_dir);
    std::string error;
    check(game::load_session_state(*g.s, ByteView(buf.data(), buf.size()), &error), "loads " + error);
    const game::HeroPotions& q = g.hero().potions();
    check(q.against_undead == p.against_undead && q.mentor == p.mentor && q.poison.value == p.poison.value &&
              q.poison.seconds == p.poison.seconds && q.poison.ticker.gathered == p.poison.ticker.gathered,
          "potions and poison survive save and load");

    p.against_undead = 0.5;
    p.poison.seconds = 0.5;
    f.run(1);
    check(p.against_undead == 0 && !p.poison.active() && p.mentor > 0, "each ends at its own time");
    p.poison = poison(1000, 30);
    f.run(2);
    check(f.s->combat().hero_dead() && !p.any(), "a poison can kill, and death ends them all");
}
