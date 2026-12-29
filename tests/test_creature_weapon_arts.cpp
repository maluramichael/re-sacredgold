// The weapon arts of the creatures and their leaps (game/creature_arts.cpp, docs/combat/creature-spells.md, SAC-6320).
#include "art_fixture.h"
#include "game/creature_spells.h"
#include "game/savegame.h"

namespace {

using Phase = game::CreatureFight::Phase;

// A creature of the type and level that does not die, cells from the hero.
uint32_t artist(ArtFixture& f, int type, int cells, int skip = 0) {
    const uint32_t id = f.goblin(cells, skip, type);
    if (game::CreatureFight* fight = f.combat().ensure(id)) fight->level = fight->block.level = 20;
    return id;
}

double away(ArtFixture& f, uint32_t id) {
    const game::Creature* c = f.creature(id);
    return std::hypot(c->x - f.hero().x, c->y - f.hero().y);
}

// One decision at the distance the creature stands at.
bool decide(ArtFixture& f, uint32_t id) {
    game::Creature* c = f.creature(id);
    game::CreatureFight* fight = f.combat().ensure(id);
    fight->phase = Phase::Engaged;
    fight->cast.spell = fight->cast.stand = fight->cast.volley = 0;
    fight->cast.ready = 0;
    c->way.clear();
    c->way_floor.clear();
    c->next = 0;
    return f.combat().spells().decide(*c, *fight, away(f, id), f.combat().reach_to(id));
}

// How many of n decisions order the art; from the place where the creature stands.
int orders(ArtFixture& f, uint32_t id, int art, int n = 1000) {
    int count = 0;
    for (int i = 0; i < n; ++i) {
        decide(f, id);
        const game::CasterState& cast = f.combat().ensure(id)->cast;
        if (cast.spell == art) ++count;
    }
    return count;
}

// Orders the art at the hero and counts the strikes that land on him or miss him.
struct Seen {
    int strikes = 0;
    int64_t damage = 0;
};
Seen perform(ArtFixture& f, uint32_t id, int art, double seconds) {
    f.combat().script_health(0, 100);
    (void)f.combat().take_events();
    const int64_t before = f.combat().stats().damage_taken;
    f.combat().spells().start(*f.creature(id), *f.combat().ensure(id), art, {f.hero().x, f.hero().y});
    Seen seen;
    for (int i = 0; i < int(seconds / kDt); ++i) {
        f.run(kDt);
        const game::CreatureFight* fight = f.combat().fight(id);
        for (const game::CombatEvent& e : f.combat().take_events())
            if (e.kind == game::CombatEvent::Kind::Woosh && e.actor == id && fight->cast.spell == art) ++seen.strikes;
        if (fight->phase != Phase::Strike) break;
    }
    seen.damage = f.combat().stats().damage_taken - before;
    return seen;
}

bool within(int n, int low, int high) {
    return n >= low && n <= high;
}

}  // namespace

// Without game data: who has the arts and the rolls by difficulty.
SACRED_TEST(combat_creature_weapon_arts_tables) {
    using game::CasterKind;
    using rules::Difficulty;
    check(game::caster_kind(146) == CasterKind::IceChampion && game::caster_kind(363) == CasterKind::MiniMummy &&
              game::caster_kind(219) == CasterKind::Dryad && game::caster_kind(350) == CasterKind::HellGolem &&
              game::caster_kind(344) == CasterKind::Fetzer && game::caster_kind(354) == CasterKind::Queen,
          "weapon arts by type");
    check(game::art_chance(50, Difficulty::Bronze) == 10 && game::art_chance(30, Difficulty::Silver) == 18 &&
              game::art_chance(15, Difficulty::Gold) == 12 && game::art_chance(15, Difficulty::Platinum) == 15 &&
              game::art_chance(15, Difficulty::Niobium) == 19,
          "chance floor(b p / 100)");
    check(game::creature_art(1067) && game::creature_art(1043) && !game::creature_art(1049) && !game::creature_art(5),
          "the arts of this file");
}

// 1067 and 1066: the ice elf champion.
SACRED_TEST_DATA(combat_creature_weapon_arts_champion) {
    ArtFixture f(game_dir, 1);
    const uint32_t id = artist(f, 146, 1);
    const int flurry = orders(f, id, 1067, 3000), hard = orders(f, id, 1066, 3000);
    check(within(flurry, 400, 600) && within(hard, 400, 600),
          "each in one decision of six: " + std::to_string(flurry) + ", " + std::to_string(hard));
    const Seen many = perform(f, id, 1067, 8.0), one = perform(f, id, 1066, 8.0);
    check(many.strikes >= 2, "1067 strikes at every hit point: " + std::to_string(many.strikes));
    check(one.strikes == 1, "1066 strikes once: " + std::to_string(one.strikes));
    f.clear();
    const uint32_t distant = artist(f, 146, 8);
    check(orders(f, distant, 1067, 200) + orders(f, distant, 1066, 200) == 0, "not from afar");
}

// 1067 of the Fetzers and queens, 1059 of the hell golems, by their rolls on bronze: R(1, 100) < 10, 6 and 3.
SACRED_TEST_DATA(combat_creature_weapon_arts_rolls) {
    ArtFixture f(game_dir, 1);
    const struct {
        int type, art, low, high;
    } cases[] = {{202, 1067, 200, 350}, {344, 1067, 100, 210}, {247, 1067, 200, 350},
                 {354, 1067, 200, 350}, {204, 1059, 30, 95},   {350, 1059, 30, 95}};
    for (const auto& k : cases) {
        f.clear();
        const uint32_t id = artist(f, k.type, 1);
        const int n = orders(f, id, k.art, 3000);
        check(within(n, k.low, k.high), "type " + std::to_string(k.type) + ": " + std::to_string(n) + " of 3000");
        const Seen seen = perform(f, id, k.art, 9.0);
        check(seen.strikes >= 1, "and it strikes " + std::to_string(seen.strikes) + " times");
    }
}

// An art ordered from afar waits until its maker has come up; a Fetzer beside another may turn careful.
SACRED_TEST_DATA(combat_creature_weapon_arts_fetzer) {
    ArtFixture f(game_dir, 1);
    const uint32_t distant = artist(f, 202, 8);
    game::CreatureFight* fight = f.combat().ensure(distant);
    for (int i = 0; i < 500 && !fight->cast.wanted; ++i) decide(f, distant);
    check(fight->cast.wanted == 1067 && fight->cast.spell == 0, "the order stands, nothing strikes from afar");
    check(fight->cast.mark == game::CreatureSpells::kBold, "alone he is bold (0x217)");
    bool struck = false;
    for (int i = 0; i < 60 * 12 && !struck; ++i) {
        f.run(kDt);
        struck = fight->phase == Phase::Strike && fight->cast.spell == 1067;
    }
    check(struck, "he comes up and does it");
    int careful = 0;
    const uint32_t second = artist(f, 202, 3, 1);
    f.combat().script_attack(distant, 0);
    for (int i = 0; i < 300; ++i) {
        f.combat().ensure(second)->cast.mark = game::CreatureSpells::kUnmarked;
        decide(f, second);
        if (f.combat().ensure(second)->cast.mark == game::CreatureSpells::kCareful) ++careful;
    }
    check(within(careful, 60, 145), "beside another one careful in a third (0x21B): " + std::to_string(careful));
}

// 1043: the flowers leap from 400 to 800, through the air, without a strike.
SACRED_TEST_DATA(combat_creature_weapon_arts_flower_leap) {
    ArtFixture f(game_dir, 1);
    const uint32_t id = artist(f, 186, 11);
    const double from = away(f, id);
    check(from >= 400.0 && from < 800.0, "stands at " + num(from));
    const int64_t before = f.combat().stats().damage_taken;
    game::CreatureFight* fight = f.combat().ensure(id);
    for (int i = 0; i < 2000 && fight->cast.spell != 1043; ++i) decide(f, id);
    check(fight->cast.spell == 1043, "the leap is ordered");
    double height = 0;
    for (int i = 0; i < 240 && fight->phase == Phase::Strike; ++i) {
        f.run(kDt);
        height = (std::max)(height, f.creature(id)->lift);
    }
    check(height > 20.0 && f.creature(id)->lift == 0, "it flies " + num(height) + " high and lands");
    check(away(f, id) < 200.0, "beside the hero: " + num(away(f, id)));
    check(f.combat().stats().damage_taken == before, "the leap itself does not strike");
}

// The mini mummies: 1059 by the roll, round the hero while two others strike.
SACRED_TEST_DATA(combat_creature_weapon_arts_mummies) {
    ArtFixture f(game_dir, 1);
    const uint32_t id = artist(f, 192, 1);
    const int n = orders(f, id, 1059, 3000);
    check(within(n, 150, 280), "1059 in 7 of 100: " + std::to_string(n) + " of 3000");
    const Seen seen = perform(f, id, 1059, 9.0);
    check(seen.strikes >= 2, "it strikes " + std::to_string(seen.strikes) + " times");

    const uint32_t mates[] = {artist(f, 192, 1, 1), artist(f, 192, 1, 2)};
    f.creature(id)->group = 77;
    for (const uint32_t mate : mates) {
        f.creature(mate)->group = 77;
        f.combat().ensure(mate)->phase = Phase::Strike;
    }
    check(decide(f, id) && f.creature(id)->moving() && f.combat().ensure(id)->cast.stand == 15,
          "while two of its group strike it runs about");
}

// Their leader blinks away, takes a dagger and throws volleys (1013).
SACRED_TEST_DATA(combat_creature_weapon_arts_daggers) {
    ArtFixture f(game_dir, 1);
    const uint32_t id = artist(f, 363, 1);
    const int reach = f.combat().reach_to(id);
    for (int i = 0; i < 200 && away(f, id) < 1.5 * reach; ++i) decide(f, id);
    check(away(f, id) > 2.0 * reach, "too near it blinks to three reaches: " + num(away(f, id)));

    game::CreatureFight* fight = f.combat().ensure(id);
    const auto armed = [&] {
        const auto& held = f.creature(id)->equipment;
        return std::count(held.begin(), held.end(), 1712) == 1;
    };
    for (int i = 0; i < 200 && !armed(); ++i) decide(f, id);
    check(armed(), "takes a dagger");
    for (int i = 0; i < 200 && fight->cast.spell != 1013; ++i) decide(f, id);
    check(fight->cast.spell == 1013 && within(fight->cast.volley, 2, 4), "and throws a volley");
    const int volley = fight->cast.volley;
    f.combat().script_health(0, 100);
    int throws = 1;
    double last = fight->phase_time;
    for (int i = 0; i < 60 * 5 && (fight->cast.spell == 1013 || fight->cast.volley > 0); ++i) {
        f.run(kDt);
        if (fight->cast.spell == 1013 && fight->phase_time < last) ++throws;
        last = fight->phase_time;
    }
    check(throws == volley + 1, std::to_string(throws) + " throws");

    f.clear();
    const uint32_t thrower = artist(f, 363, 6);  // where nothing stands between them
    int64_t damage = 0;
    for (int i = 0; i < 12 && damage == 0; ++i) damage = perform(f, thrower, 1013, 1.5).damage;
    check(damage > 0, "a dagger strikes the hero");
}

// The dryads: 1003 out of sight, then the bow; 1062, 1004 and 1008 from afar.
SACRED_TEST_DATA(combat_creature_weapon_arts_dryad) {
    ArtFixture f(game_dir, 1);
    const uint32_t id = artist(f, 218, 6);
    game::CreatureFight* fight = f.combat().ensure(id);
    check(away(f, id) >= 2.0 * f.combat().reach_to(id), "stands off");
    for (const int art : {1062, 1004, 1008}) {
        const int n = orders(f, id, art, 1800);
        check(within(n, 60, 145), std::to_string(art) + " in one decision of 18: " + std::to_string(n));
        int64_t damage = 0;
        for (int i = 0; i < 12 && damage == 0; ++i) {
            f.combat().script_health(0, 100);
            const int64_t before = f.combat().stats().damage_taken;
            f.combat().spells().start(*f.creature(id), *fight, art, {f.hero().x, f.hero().y});
            f.run(2.0);
            damage = f.combat().stats().damage_taken - before;
        }
        check(damage > 0, std::to_string(art) + " strikes the hero");
    }

    // A place to leap to: straight across the first wall found around her.
    game::Creature* c = f.creature(id);
    const double x = c->x, y = c->y;
    f.combat().spells().start(*c, *fight, 1003, {x + 0.7 * (f.hero().x - x), y + 0.7 * (f.hero().y - y)});
    f.run(2.0);
    check(std::hypot(f.creature(id)->x - x, f.creature(id)->y - y) > 40.0, "1003 carries her off");
    check(fight->cast.mark == game::CreatureSpells::kLanded || fight->cast.mark == game::CreatureSpells::kUnmarked,
          "and marks her");
    f.creature(id)->x = x;
    f.creature(id)->y = y;
    fight->cast.mark = game::CreatureSpells::kLanded;
    check(decide(f, id) && fight->cast.spell == game::kBowShot, "landed she shoots");
    const auto& held = f.creature(id)->equipment;
    check(std::count(held.begin(), held.end(), 1732) + std::count(held.begin(), held.end(), 1733) == 1,
          "with a bow she made");
}

// What is under way comes back with a saved game: the leap, the volley, the order, the mark.
SACRED_TEST_DATA(combat_creature_weapon_arts_save) {
    ArtFixture f(game_dir, 1);
    game::CreatureSpells& spells = f.combat().spells();
    const uint32_t flower = artist(f, 186, 11), thrower = artist(f, 363, 6, 1), fetzer = artist(f, 202, 6, 2);
    game::CreatureFight* fight = f.combat().ensure(flower);
    spells.start(*f.creature(flower), *fight, 1043, {f.hero().x, f.hero().y});
    for (int i = 0; i < 240 && f.creature(flower)->lift < 10.0; ++i) f.run(kDt);
    check(f.creature(flower)->lift >= 10.0, "the flower is in the air");
    f.combat().ensure(thrower)->cast.volley = 3;
    f.combat().ensure(fetzer)->cast.wanted = 1067;
    f.combat().ensure(fetzer)->cast.mark = game::CreatureSpells::kCareful;
    const std::vector<uint8_t> state = game::save_session(*f.s);

    spells.reset();
    for (const uint32_t id : {flower, thrower, fetzer}) f.combat().ensure(id)->cast = game::CasterState();
    std::string err;
    check(game::load_session_state(*f.s, ByteView(state.data(), state.size()), &err), "load: " + err);
    const game::CasterState &volley = f.combat().ensure(thrower)->cast, &order = f.combat().ensure(fetzer)->cast;
    check(volley.volley == 3 && order.wanted == 1067 && order.mark == game::CreatureSpells::kCareful,
          "volley, order and mark are back");
    f.creature(thrower)->gone = f.creature(fetzer)->gone = true;
    for (int i = 0; i < 120 && away(f, flower) > 1.0; ++i) f.run(kDt);
    check(away(f, flower) < 60.0, "the flower lands where it was going: " + num(away(f, flower)));
    check(f.creature(flower)->lift < 60.0, "and comes down");
}

// A player of a network game sees the leap's height and the arrows without being struck by them.
SACRED_TEST_DATA(combat_creature_weapon_arts_shown) {
    ArtFixture f(game_dir, 1);
    game::CreatureSpells& spells = f.combat().spells();
    const uint32_t id = artist(f, 218, 6);
    f.creature(id)->remote = true;
    const double x = f.creature(id)->x;
    const int64_t before = f.combat().stats().damage_taken;
    spells.show({id, 1062, 5, f.hero().x, f.hero().y, 0});
    size_t flying = 0;
    double height = 0;
    for (int i = 0; i < 180; ++i) {
        f.run(kDt);
        flying = (std::max)(flying, spells.flying());
    }
    spells.show({id, 1003, 5, f.hero().x, f.hero().y, 0});
    for (int i = 0; i < 180; ++i) {
        f.run(kDt);
        height = (std::max)(height, f.creature(id)->lift);
    }
    check(flying == 1 && height > 10.0, "arrow and leap are seen");
    check(f.creature(id)->x == x && f.combat().stats().damage_taken == before, "they move and strike nobody");
}

// ---- the archers (game/creature_archer.cpp, 0x4DBFC0) --------------------------------------------------------------

namespace {

constexpr uint32_t kShortBow = 1732;

// A thief (type 313) with a weapon in place of his own.
uint32_t archer(ArtFixture& f, int cells, uint32_t weapon = kShortBow, int skip = 0) {
    const uint32_t id = artist(f, 313, cells, skip);
    if (!id) return 0;
    f.creature(id)->equipment = {int32_t(weapon)};
    f.combat().refresh_block(id);
    return id;
}

bool hero_seen(ArtFixture& f, uint32_t id) {
    const game::Creature* c = f.creature(id);
    return game::straight_line(f.s->terrain(), game::CellPos{c->cell_x(), c->cell_y(), c->floor},
                               game::CellPos{f.hero().cell_x(), f.hero().cell_y(), -1}, nullptr);
}

enum class Sight { Free, Blocked };

// Walkable, with a way to the hero, and seen by him or not.
bool fits(ArtFixture& f, const game::CellPos& at, Sight sight) {
    game::Terrain& t = f.s->terrain();
    const game::CellPos hero{f.hero().cell_x(), f.hero().cell_y(), 0};
    if (!t.walkable(at.x, at.y, 0)) return false;
    const bool seen = game::straight_line(t, at, game::CellPos{hero.x, hero.y, -1}, nullptr);
    if (seen != (sight == Sight::Free)) return false;
    const game::Path way = game::find_path(t, at, hero);
    return way.found && !way.partial;
}

// Puts the archer on the nearest cell that fits, from `from` units off the hero on.
bool place(ArtFixture& f, uint32_t id, double from, Sight sight) {
    constexpr int kCells = 25;
    double best = kCells * game::kCellUnits;
    game::CellPos found;
    for (int i = 0; i < (2 * kCells + 1) * (2 * kCells + 1); ++i) {
        const int dx = i % (2 * kCells + 1) - kCells, dy = i / (2 * kCells + 1) - kCells;
        const game::CellPos at{f.hero().cell_x() + dx, f.hero().cell_y() + dy, 0};
        const double d = std::hypot(dx, dy) * game::kCellUnits;
        if (d < from || d >= best || !fits(f, at, sight)) continue;
        best = d;
        found = at;
    }
    game::Creature* c = f.creature(id);
    c->x = c->home_x = game::cell_center_units(found.x);
    c->y = c->home_y = game::cell_center_units(found.y);
    return best < kCells * game::kCellUnits;
}

}  // namespace

// He strikes the hero from where he stands, shot after shot, with two ticks of the world between them (0x53AB6F).
SACRED_TEST_DATA(combat_creature_archer_shoots) {
    ArtFixture f(game_dir, 1);
    for (const uint32_t weapon : {1732u, 1733u}) {
        f.clear();
        const uint32_t id = archer(f, 8, weapon);
        const double x = f.creature(id)->x, y = f.creature(id)->y, from = away(f, id);
        check(from > 300.0 && from < 800.0 && from > 3.0 * f.combat().reach_to(id), "stands off at " + num(from));
        f.combat().script_health(0, 100);
        const int64_t before = f.combat().stats().damage_taken;
        f.combat().script_attack(id, 0);
        const game::CreatureFight* fight = f.combat().fight(id);
        int shots = 0, blows = 0, gap = 0, shortest = 1000;
        bool shooting = false;
        for (int i = 0; i < 60 * 15; ++i) {
            f.combat().script_health(0, 100);
            f.run(kDt);
            const bool strike = fight->phase == Phase::Strike;
            if (strike && fight->cast.spell != game::kBowShot) ++blows;
            if (strike && !shooting) {
                if (shots++ > 0) shortest = (std::min)(shortest, gap);
                gap = 0;
            }
            if (!strike) ++gap;
            shooting = strike;
        }
        check(shots >= 3 && blows == 0, std::to_string(shots) + " shots, no strike by hand");
        check(shortest >= 2, "a rest between two shots: " + std::to_string(shortest) + " pictures");
        check(f.combat().stats().damage_taken > before, "the arrows strike the hero");
        check(std::hypot(f.creature(id)->x - x, f.creature(id)->y - y) < 1.0, "and he has not walked up");
    }
}

// Behind a wall he holds his arrow and walks round it; what he shoots, he shoots in sight of the hero.
SACRED_TEST_DATA(combat_creature_archer_wall) {
    ArtFixture f(game_dir, 1);
    const uint32_t id = archer(f, 8);
    check(place(f, id, 350.0, Sight::Blocked) && !hero_seen(f, id),
          "he does not see the hero from " + num(away(f, id)));
    check(orders(f, id, game::kBowShot, 300) == 0, "no shot through the wall");
    f.combat().script_attack(id, 0);
    const game::CreatureFight* fight = f.combat().fight(id);
    int blind = 0, shots = 0;
    bool shooting = false;
    for (int i = 0; i < 60 * 60 && shots < 3; ++i) {
        f.combat().script_health(0, 100);
        f.run(kDt);
        const bool strike = fight->phase == Phase::Strike && fight->cast.spell == game::kBowShot;
        if (strike && !shooting) {
            ++shots;
            if (!hero_seen(f, id)) ++blind;
        }
        shooting = strike;
    }
    check(shots >= 1 && blind == 0,
          "he comes round and shoots: " + std::to_string(shots) + ", blind " + std::to_string(blind));
}

// Under 300 he steps back, over 800 he comes nearer, both without a strike.
SACRED_TEST_DATA(combat_creature_archer_distance) {
    ArtFixture f(game_dir, 1);
    const uint32_t near_one = archer(f, 3);
    const double close = away(f, near_one);
    check(close < 250.0, "stands at " + num(close));
    check(decide(f, near_one) && f.creature(near_one)->moving(), "too near he walks");
    double most = close;
    for (int i = 0; i < 60 * 4; ++i) {
        f.combat().script_health(0, 100);
        f.run(kDt);
        most = (std::max)(most, away(f, near_one));
    }
    check(most > close + 50.0, "away from the hero, to " + num(most));

    f.clear();
    const uint32_t distant = archer(f, 8);
    check(place(f, distant, 850.0, Sight::Blocked), "stands too far: " + num(away(f, distant)));
    check(orders(f, distant, game::kBowShot, 50) == 0, "no shot from there");
    f.combat().script_attack(distant, 0);
    const game::CreatureFight* fight = f.combat().fight(distant);
    for (int i = 0; i < 60 * 30 && fight->cast.spell != game::kBowShot; ++i) f.run(kDt);
    check(fight->cast.spell == game::kBowShot && away(f, distant) > 300.0, "he shoots from " + num(away(f, distant)));
}

// Attacked at arm's length he draws a blade by a coin (0x4D4B70) and takes a bow again once the hero is off (0x4D4A80).
SACRED_TEST_DATA(combat_creature_archer_blade) {
    ArtFixture f(game_dir, 1);
    const uint32_t id = archer(f, 1);
    const auto weapon_class = [&] { return f.combat().pose(id).weapon_class; };
    decide(f, id);
    check(weapon_class() == 7, "left alone he keeps his bow");
    f.combat().attack_until_dead(id);
    f.run(0.2);
    game::CreatureFight* fight = f.combat().ensure(id);
    // Not every blade is given back: try until he has one that is.
    for (int i = 0; i < 400 && fight->cast.mark != game::CreatureSpells::kBladeDrawn; ++i) {
        if (weapon_class() != 7) {
            f.creature(id)->equipment = {int32_t(kShortBow)};
            f.combat().refresh_block(id);
        }
        decide(f, id);
    }
    check(fight->cast.mark == game::CreatureSpells::kBladeDrawn && weapon_class() != 7 && weapon_class() != 0,
          "he holds a blade");
    check(!decide(f, id), "and strikes with it");
    f.combat().cancel();
    place(f, id, 400.0, Sight::Free);
    decide(f, id);
    check(weapon_class() == 7 && fight->cast.mark == game::CreatureSpells::kUnmarked, "from afar the bow again");
}

// An undead archer within 150 lets the bow fall in one decision of four and goes on with his hands.
SACRED_TEST_DATA(combat_creature_archer_undead) {
    ArtFixture f(game_dir, 1);
    int type = 0;
    for (int t = 1; t < 700 && !type; ++t) {
        const CreatureRecord* rec = f.s->data().creatures.find(uint32_t(t));
        if (rec && rec->creature_class == 5 && game::caster_kind(t) == game::CasterKind::None) type = t;
    }
    const uint32_t id = artist(f, type, 1);
    f.creature(id)->equipment = {int32_t(kShortBow)};
    f.combat().refresh_block(id);
    check(away(f, id) < 150.0, "type " + std::to_string(type) + " stands at " + num(away(f, id)));
    (void)f.combat().take_drops();
    int decisions = 0;
    while (decisions < 100 && f.combat().drops().empty()) decide(f, id), ++decisions;
    check(f.combat().drops().size() == 1 && f.combat().drops()[0].item.type == kShortBow,
          "the bow lies on the ground after " + std::to_string(decisions) + " decisions");
    check(f.creature(id)->equipment.empty() && !decide(f, id), "he fights on with his hands");
}
