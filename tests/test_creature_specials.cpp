// The specials of single creature types and the missing spell parts (docs/combat/creature-spells.md, SAC-6136).
#include "art_fixture.h"
#include "game/creature_spells.h"
#include "rules/item_sets.h"

namespace {

// A creature of the type at this level that does not die, cells from the hero.
struct Place {
    int cells = 6, skip = 0;
};
uint32_t special(ArtFixture& f, int type, int level, Place at = {}) {
    const uint32_t id = f.goblin(at.cells, at.skip, type);
    if (game::CreatureFight* fight = f.combat().ensure(id)) fight->level = fight->block.level = level;
    return id;
}

void order(ArtFixture& f, uint32_t id, int spell, game::SpellAim at) {
    f.combat().spells().start(*f.creature(id), *f.combat().ensure(id), spell, at);
}

// Orders the cast at the hero and runs; the damage the hero took.
int64_t cast(ArtFixture& f, uint32_t id, int spell, double seconds = 1.5) {
    f.combat().script_health(0, 100);
    const int64_t before = f.combat().stats().damage_taken;
    order(f, id, spell, {f.hero().x, f.hero().y});
    f.run(seconds);
    return f.combat().stats().damage_taken - before;
}

// Lets the creature decide, without its world's ticks, until done says so; at most 2000 times.
template <class Done>
bool decide_until(ArtFixture& f, uint32_t id, Done done) {
    for (int i = 0; i < 2000; ++i) {
        game::Creature* c = f.creature(id);
        game::CreatureFight* fight = f.combat().ensure(id);
        fight->phase = game::CreatureFight::Phase::Engaged;
        fight->cast.stand = 0;
        fight->cast.ready = 0;
        c->way.clear();
        c->way_floor.clear();
        c->next = 0;
        const double d = std::hypot(c->x - f.hero().x, c->y - f.hero().y);
        f.combat().spells().decide(*c, *fight, d, f.combat().reach_to(id));
        if (done(*c, *fight)) return true;
    }
    return false;
}

int near_of_type(ArtFixture& f, int type) {
    int n = 0;
    for (const game::Creature& c : f.s->population().creatures())
        if (!c.gone && c.type == type && std::hypot(c.x - f.hero().x, c.y - f.hero().y) < 2000) ++n;
    return n;
}

}  // namespace

// Without game data: who has a special, the scripts' spell names, what gets summoned, the sets' magic defence.
SACRED_TEST(combat_creature_specials_tables) {
    using game::CasterKind;
    check(game::caster_kind(34) == CasterKind::Trapper && game::caster_kind(81) == CasterKind::Trapper &&
              game::caster_kind(271) == CasterKind::BlackMage && game::caster_kind(141) == CasterKind::IceDruid &&
              game::caster_kind(697) == CasterKind::Sharifa && game::caster_kind(55) == CasterKind::Spider &&
              game::caster_kind(333) == CasterKind::Flower,
          "specials by type");
    check(game::scripted_spell("ECS_METEOR") == 26 && game::scripted_spell("ECS_BIGSUMMON543") == 3 &&
              game::scripted_spell("ECS_HELLFIRE") == 255 && game::scripted_spell("ECS_NOSPELL") == 255 &&
              game::scripted_spell("") == 0,
          "tag 0x67 names");
    constexpr bool kFirst = false, kSecond = true;
    check(game::summoned_type(263, kFirst) == 543 && game::summoned_type(312, kSecond) == 70 &&
              game::summoned_type(143, kFirst) == 142 && game::summoned_type(48, kFirst) == 545,
          "summoned by caster");
    const float three = rules::set_sums({{44, 3}}, rules::Difficulty::Bronze).magic_defence;
    const float two = rules::set_sums({{44, 2}}, rules::Difficulty::Bronze).magic_defence;
    check(three > 0 && two == 0, "set 44 gives magic defence from three pieces");
}

SACRED_TEST_DATA(combat_creature_specials_traps) {
    ArtFixture f(game_dir, 1);
    const uint32_t bomber = special(f, 81, 20);
    check(decide_until(f, bomber, [](auto&, auto& fight) { return fight.cast.spell == 1049; }), "81 throws the bomb");
    f.run(3.0);
    check(f.combat().stats().damage_taken > 0, "the bomb burns the hero");
    f.clear();

    const uint32_t lich = special(f, 34, 20);
    const int64_t first = cast(f, lich, 1052, 2.0);
    const int64_t before = f.combat().stats().damage_taken;
    f.combat().script_health(lich, 0);  // dead, its ground stays
    f.run(3.0);
    check(first > 0 && f.combat().stats().damage_taken > before, "the venom ground strikes on every second");
}

SACRED_TEST_DATA(combat_creature_specials_druid) {
    ArtFixture f(game_dir, 1);
    const uint32_t druid = special(f, 141, 20, {1});
    check(decide_until(f, druid,
                       [](auto&, auto& fight) {
                           return fight.cast.spell == 17 || fight.cast.spell == 1018 || fight.cast.spell == 1019;
                       }),
          "near, the ice druid takes its staff arts or light blades");
    f.run(3.0);
    for (const int art : {17, 1018, 1019}) check(cast(f, druid, art, 2.5) > 0, "strikes: " + std::to_string(art));
}

SACRED_TEST_DATA(combat_creature_specials_black_magician) {
    ArtFixture f(game_dir, 1);
    const uint32_t mage = special(f, 271, 10, {1});
    const double x = f.creature(mage)->x, y = f.creature(mage)->y;
    check(decide_until(f, mage, [&](auto& c, auto&) { return std::hypot(c.x - x, c.y - y) > 60.0; }),
          "too near, he teleports");
}

SACRED_TEST_DATA(combat_creature_specials_dryad) {
    ArtFixture f(game_dir, 1);
    const uint32_t dryad = special(f, 216, 20, {3});
    f.combat().attack(dryad);
    const double x = f.creature(dryad)->x, y = f.creature(dryad)->y;
    check(decide_until(f, dryad, [&](auto& c, auto&) { return std::hypot(c.x - x, c.y - y) > 40.0; }),
          "the dryad druid blinks");
    check(f.combat().spells().flying() > 6, "and thorns grow at the hero");
}

SACRED_TEST_DATA(combat_creature_specials_spiders) {
    ArtFixture f(game_dir, 1);
    const uint32_t queen = special(f, 348, 20);
    check(cast(f, queen, game::kSpit, 2.0) > 0, "the spit flies to the hero");
    f.clear();

    const uint32_t medium = special(f, 75, 20, {3});
    int64_t shot = 0;
    for (int i = 0; i < 6 && shot == 0; ++i) shot = cast(f, medium, game::kShot);
    check(shot > 0, "the medium spider's shot");
    f.clear();

    const uint32_t giant = special(f, 55, 20);
    const int before = near_of_type(f, 75);
    cast(f, giant, game::kYoung);
    check(near_of_type(f, 75) >= before + 2, "the giant spider brings young");
    f.clear();

    const uint32_t flower = special(f, 186, 20);
    check(decide_until(f, flower, [](auto& c, auto& fight) { return !c.moving() && fight.cast.spell == game::kSpit; }),
          "the flower spits and stays");
}

SACRED_TEST_DATA(combat_creature_specials_breath) {
    ArtFixture f(game_dir, 1);
    const uint32_t dragon = special(f, 52, 20, {4});
    check(cast(f, dragon, game::kBreath, 1.0) == 0, "no fire in the first second");
    f.run(3.5);
    check(f.combat().stats().damage_taken > 0, "the ground fires burn");
}

SACRED_TEST_DATA(combat_creature_specials_summons) {
    ArtFixture f(game_dir, 1);
    const uint32_t priest = special(f, 312, 20);
    const int before = near_of_type(f, 68) + near_of_type(f, 70);
    cast(f, priest, 3, 2.0);
    check(near_of_type(f, 68) + near_of_type(f, 70) == before + 1, "spell 3 summons beside the hero");
    f.clear();

    const uint32_t shaman = special(f, 127, 10);
    const int goblins = near_of_type(f, 76) + near_of_type(f, 118);
    // Where nobody stands: beside the hero, out of the ball's reach.
    game::Terrain& t = f.s->terrain();
    double x = 0, y = 0;
    for (int k = 2; k < 8 && x == 0; ++k)
        for (const auto& [dx, dy] : {std::pair<int, int>{1, 0}, {0, 1}, {-1, 0}, {0, -1}}) {
            const int cx = f.hero().cell_x() + dx * k, cy = f.hero().cell_y() + dy * k;
            if (x == 0 && t.walkable(cx, cy, 0)) x = game::cell_center_units(cx), y = game::cell_center_units(cy);
        }
    order(f, shaman, 53, {x, y});
    f.run(3.0);
    check(near_of_type(f, 76) + near_of_type(f, 118) > goblins, "the goblins' ball that misses brings a goblin");
}

SACRED_TEST_DATA(combat_creature_specials_shields) {
    ArtFixture f(game_dir, 1);
    const uint32_t priest = special(f, 76, 10), mate = special(f, 76, 10, {1, 1});
    game::CreatureFight* mf = f.combat().ensure(mate);
    const float defense = mf->block.defense, fire = mf->block.resistance[rules::kFire];
    f.combat().ensure(priest)->cast.aid = mate;
    cast(f, priest, 2);
    check(mf->block.defense > defense || mf->block.resistance[rules::kFire] > fire, "stone skin on the friend");
    check(f.combat().spells().boosted(mate), "marked as shielded");
    f.run(120.0);
    check(!f.combat().spells().boosted(mate) && std::fabs(mf->block.defense - defense) < 0.01f &&
              std::fabs(mf->block.resistance[rules::kFire] - fire) < 0.01f,
          "and taken back");
    f.clear();

    const uint32_t caster = special(f, 76, 10), beside = special(f, 76, 10, {1});
    f.combat().ensure(caster)->cast.aid = beside;
    check(cast(f, caster, 24, 4.0) > 0, "the friend's fire skin burns the hero beside it");
}

SACRED_TEST_DATA(combat_creature_specials_knock_and_defence) {
    ArtFixture f(game_dir, 1);
    const uint32_t wind = special(f, 76, 50, {2});
    const double cx = f.creature(wind)->x, cy = f.creature(wind)->y;
    const double before = std::hypot(f.hero().x - cx, f.hero().y - cy);
    cast(f, wind, 29, 2.0);
    check(std::hypot(f.hero().x - cx, f.hero().y - cy) > before + 15.0 && f.combat().spells().hero_held(),
          "29 pushes a hero far below the caster away and holds him");
    again(f);
    f.run(4.0);

    const uint32_t mage = special(f, 76, 10);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast): a test hero has no item with effect 858 at hand
    const_cast<rules::CombatBlock&>(f.ch().block()).magic_defence = 1e9f;
    check(cast(f, mage, 5, 3.0) == 0, "magic defence turns the fireball aside");
}

SACRED_TEST_DATA(combat_creature_specials_sharifa) {
    ArtFixture f(game_dir, 1);
    const uint32_t foe = special(f, 76, 1, {3});
    const uint32_t ally = special(f, 697, 30, {2, 1});
    game::Creature* a = f.creature(ally);
    a->hostile = false;
    a->flags = 0;
    f.combat().ensure(ally)->hostile = f.combat().ensure(ally)->attackable = false;
    f.combat().attack(foe);  // the foe fights
    f.combat().script_health(0, 20);
    const int low = f.combat().hero_health();
    bool healed = false;
    for (int i = 0; i < 60 && !healed; ++i) {
        f.run(0.5);
        healed = f.combat().hero_health() > low + f.combat().hero_max_health() / 20;
    }
    check(healed, "she heals the hero");
    f.combat().script_health(0, 100);
    f.run(40.0);
    check(f.lost(foe) > 0, "and her spells strike his foe");
}
