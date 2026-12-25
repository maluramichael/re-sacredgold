// Easter eggs and special equipment that guides name, checked against the scripts of 2.28 (docs/abweichungen.md,
// "Easter Eggs und Sonderausrüstung"): Jason's mask and machete, Jacquaire's Battle Uniform, the Seraphim's lightsaber
// and the island only a Battle Mage's phase shift reaches.
#include "art_fixture.h"
#include "rules/item_rules.h"
#include "script/interpreter.h"

namespace {

constexpr bool kSyncSectors = true;  // so that Sector*Init runs
constexpr int kSeraphim = 1, kGladiator = 2, kMage = 3;
constexpr uint32_t kMachete = 1820, kHockeyMask = 3268, kSaberOfLight = 3072, kBizarreBook = 4304;
constexpr uint32_t kJacquaire[] = {1741, 1217, 3846, 3852};  // axe, shield, helmet, armour

struct World {
    ArtFixture f;
    World(const std::string& dir, int hero_class) : f(dir, hero_class, kSyncSectors) {
        for (int i = 0; i < 8 && f.in->window_open(); ++i) {  // the greeting of the class
            f.in->choose(0);
            f.run(0.2);
        }
    }
    void call(const std::string& function) const {
        check(f.s->interpreter().run_function(function), "script function " + function);
    }
    bool has(int quest, uint32_t flag) const { return (f.s->interpreter().quest_flags(quest) & flag) != 0; }
    game::Creature* find(const std::string& name) const { return f.s->population().find_creature(name); }
    void stand(int cx, int cy) {
        f.s->game().place_hero(game::CellPos{cx, cy, 0});
        f.run(0.5);
    }
    void slay(const std::string& name) {
        game::Creature* c = find(name);
        check(c != nullptr, "creature exists: " + name);
        if (c) f.combat().script_health(c->id, 0);
        f.run(0.3);
    }
    const interact::GroundItem* on_ground(uint32_t type) const {
        for (const interact::GroundItem& g : f.in->ground_items())
            if (g.item.type == type) return &g;
        return nullptr;
    }
    // Picks an item up from the ground; false when it does not lie there.
    bool take(uint32_t type) const {
        const interact::GroundItem* g = on_ground(type);
        if (!g) return false;
        const uint32_t object = g->object;
        return f.in->use_now(object) && !on_ground(type);
    }
    rules::RequirementResult wear(uint32_t type, int hero_class) const {
        rules::RequirementInput who;
        who.hero_class = hero_class;
        who.level = 200;
        who.attributes.fill(1000);
        const WeaponRecord* w = f.s->data().weapons.find(type);
        return w ? rules::check_requirements(w->values, who) : rules::RequirementResult::WrongClass;
    }
    bool gladiator_only(uint32_t type) const {
        for (const int c : {1, 3, 4, 5, 6, 8, 9})
            if (wear(type, c) != rules::RequirementResult::WrongClass) return false;
        return wear(type, kGladiator) == rules::RequirementResult::Ok;
    }
};

bool on_island(const game::Hero& h) {
    return h.cell_x() >= 3236 && h.cell_x() <= 3291 && h.cell_y() >= 2836 && h.cell_y() <= 2869;
}

}  // namespace

// Sector55034Init puts both on the ground, for every class; only the Gladiator may wear them.
SACRED_TEST_DATA(easter_egg_jason) {
    World w(game_dir, kGladiator);
    w.stand(3546, 2224);
    for (const uint32_t type : {kMachete, kHockeyMask}) {
        const interact::GroundItem* g = w.on_ground(type);
        const game::WorldObject* o = nullptr;
        for (const game::WorldObject& k : w.f.s->population().objects())
            if (g && k.id == g->object) o = &k;
        check(o && std::abs(o->cx - 3543) < 2 && std::abs(o->cy - 2221) < 2, "lies there: " + std::to_string(type));
        check(w.take(type), "picked up: " + std::to_string(type));
        check(w.gladiator_only(type), "only the Gladiator wears it: " + std::to_string(type));
    }
}

// Quests 9006 and 9007: thief, trader and fence hold the four parts, Jacquaire puts them on again.
SACRED_TEST_DATA(easter_egg_jacquaire) {
    World w(game_dir, kGladiator);
    check(w.find("res:17518") != nullptr, "the unknown warrior is held at the camp");
    w.call("goodie5");  // the script's own shortcut: ends 9006, Jacquaire stands at 2519,2000
    check(w.has(9007, script::kQuestSetUp) && w.find("res:17523"), "9007 is set up, Jacquaire waits");
    w.call("rghs_goodie1_start");
    check(w.has(9007, script::kQuestEntered) && w.find("res:17524"), "9007 is entered, the thief is there");
    w.stand(2583, 1826);
    w.call("rghs_goodie1_funktion");  // his dialogue: he attacks
    w.call("rghs_goodie1_funktion");  // beaten: he gives up
    w.call("Dialog:rghs_goodie1_ziel");
    w.call("rghs_goodie1_funktion");
    check(w.take(kJacquaire[0]), "the thief drops the axe");

    w.f.in->bag().take_gold(1000);
    w.stand(2487, 2138);
    w.call("rghs_goodie1_offen");
    w.f.run(0.1);  // the hero's purse follows with the next step
    check(w.f.in->bag().gold() == 200, "the trader takes 800 gold");
    check(w.take(kJacquaire[2]) && w.take(kJacquaire[3]), "the trader hands over helmet and armour");
    w.stand(2667, 2022);
    w.call("rghs_goodie1_offen2");
    w.slay("res:17529");
    check(w.take(kJacquaire[1]), "the fence drops the shield");
    w.call("rghs_goodie1_start");
    check(w.has(9007, script::kQuestFinished), "four parts end 9007");
    check(w.gladiator_only(3852) && w.gladiator_only(3846), "helmet and armour are for the Gladiator only");
}

// Captive 209: only the Seraphim is led on into the desert and gets book and saber.
SACRED_TEST_DATA(easter_egg_lightsaber) {
    World w(game_dir, kSeraphim);
    w.slay("res:17435");
    game::Creature* c = w.find("res:17436");
    check(c && w.f.in->talk_now(c->id) && w.f.in->window_open(), "the freed seraphim talks");
    w.f.in->choose(0);
    w.f.run(0.3);
    c = w.find("res:17436");
    check(c && c->cell_x() == 3973 && c->cell_y() == 3370,  // -3974,-3371 (SAC-3868)
          "the seraphim is moved into the desert");
    w.stand(3972, 3371);
    w.call("redemitmir209");
    w.call("beweise209");
    check(w.on_ground(kBizarreBook) && w.take(kSaberOfLight), "book and Magic Saber of Light");
}

// The second start of the multiplayer game lies on an island in the water by Silver Creek.
SACRED_TEST_DATA(easter_egg_island) {
    World w(game_dir, kMage);
    ArtFixture& f = w.f;
    f.arts().learn_all();
    w.stand(3297, 2870);
    f.clear();
    check(!on_island(f.hero()), "the mage stands on the shore");
    f.recharge();
    const double tx = game::cell_center_units(3288), ty = game::cell_center_units(2857);
    check(started(f.arts().make(1, 0, tx, ty, 0)), "phase shift towards the island");
    f.run(4.0);
    check(on_island(f.hero()),
          "he lands on the island: " + std::to_string(f.hero().cell_x()) + "," + std::to_string(f.hero().cell_y()));
    for (const game::CellPos& c : {game::CellPos{3270, 2859, 0}, {3255, 2859, 0}, {3249, 2852, 0}, {3248, 2849, 0}}) {
        check(f.s->game().walk_to_cell(c), "he walks across the island to " + std::to_string(c.x));
        f.run(5.0);
    }
    check(std::abs(f.hero().cell_x() - 3358) < 4 && std::abs(f.hero().cell_y() - 2529) < 4,
          "the way out teleports: " + std::to_string(f.hero().cell_x()) + "," + std::to_string(f.hero().cell_y()));
}

// A wall (nibble 1) ends the phase shift, water (2) does not (0x636A60).
SACRED_TEST_DATA(phase_shift_stops_at_walls) {
    World w(game_dir, kMage);
    ArtFixture& f = w.f;
    f.arts().learn_all();
    game::Terrain& t = f.s->terrain();
    const auto wall = [&t](int x, int y) {
        const Cell* c = t.level_cell(x, y, 0);
        return c && (c->ground & 0x0F) == 1;
    };
    int x = 0, y = 0;
    for (int cy = 2480; cy < 2580 && !x; ++cy)
        for (int cx = 3190; cx < 3290 && !x; ++cx) {
            const bool gap = t.walkable(cx, cy, 0) && t.walkable(cx + 1, cy, 0) && t.walkable(cx + 2, cy, 0);
            if (gap && wall(cx + 3, cy) && wall(cx + 4, cy) && t.walkable(cx + 7, cy, 0)) x = cx, y = cy;
        }
    check(x != 0, "a wall with ground behind it near the chapel");
    w.stand(x, y);
    f.clear();
    f.recharge();
    check(started(f.arts().make(1, 0, game::cell_center_units(x + 7), game::cell_center_units(y), 0)), "phase shift");
    f.run(4.0);
    check(f.hero().cell_x() <= x + 2, "he stays before the wall: " + std::to_string(f.hero().cell_x() - x));
}
