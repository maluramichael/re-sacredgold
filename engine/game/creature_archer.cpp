// The creatures with a bow, a crossbow or a gun (docs/module-combat.md "Creatures that shoot"): the AI's state 8
// (0x4DBFC0), the blade they draw at arm's length (0x4D4B70) and the bow they take again (0x4D4A80). The shot itself is
// kBowShot of creature_arts.cpp. The dryads decide for themselves.
#include <cmath>

#include "game/creature_spells.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "rules/combat.h"
#include "rules/loot.h"

namespace sacred::game {
namespace {

constexpr double kDropsBow = 150.0;                      // the undead: nearer than this they may drop it
constexpr double kAtOnceNear = 250.0, kAtOnceFar = 650;  // the first look: shoots from here without a step
constexpr double kTooNear = 300.0, kTooFar = 800.0;
constexpr double kCloseEnough = 450.0;  // the walk to the hero ends here
constexpr int kStepsBack = 10;          // then it shoots from where it stands
constexpr double kRadians = 3.14159265358979323846 / 180.0;
constexpr int kUndead = 5;
constexpr bool kSearchWay = true;  // order_walk: round what stands in the way
constexpr int32_t kGoblin = 76, kNamedUndead = 256;

bool shoots(int weapon_class) {
    return weapon_class == 7 || weapon_class >= 12;
}

}  // namespace

bool CreatureSpells::decide_archer(Creature& c, CreatureFight& f, double d, int reach) {
    if (!shoots(c_.creature_weapon_class(c))) {
        if (f.cast.mark != kBladeDrawn || d <= reach + 100.0) return false;
        take_bow(c);
        f.cast.mark = kUnmarked;
        return true;
    }
    const CreatureRecord* rec = s_.data().creatures.find(uint32_t(c.type));
    const bool undead = rec && rec->creature_class == kUndead;
    if (undead && d < kDropsBow && c_.random().next() % 4 == 0) {
        c_.drop_weapon(c, f);
        return true;
    }
    // Its fight begins anew after every shot, and that asks for the sight (0x542B20).
    const bool seen = sees_target(c, f);
    if (f.cast.moves == 0 && d >= kAtOnceNear && d <= kAtOnceFar && seen) return cast_on_hero(c, f, kBowShot);
    if (d < kTooNear && f.cast.moves < kStepsBack) {
        if (!c.moving() && !draw_blade(c, f, d, reach)) step_back(c, f, undead);
        return true;
    }
    if (d > kTooFar) {
        come_nearer(c, f);
        return true;
    }
    if (seen || d < kTooNear) return cast_on_hero(c, f, kBowShot);
    const bool coming = f.order_x != 0 || f.order_y != 0;
    if (!c.moving() || (coming && d <= kCloseEnough)) step_aside(c, f);
    return true;
}

// Hard pressed by a hero who strikes at it, by a coin it takes a blade. Most who do take a bow again later.
bool CreatureSpells::draw_blade(Creature& c, CreatureFight& f, double d, int reach) {
    const HeroFight& hero = c_.hero();
    const bool pressed = !f.target && hero.target == c.id &&
                         (hero.phase == HeroFight::Phase::Approach || hero.phase == HeroFight::Phase::Strike);
    rules::Random& r = c_.random();
    if (d > std::floor(1.5 * reach) || !pressed || r.next() % 2 == 0) return false;
    uint32_t blade = 1753;
    if (r.next() % 4 != 0) blade = r.next() % 3 == 0 ? 1712 : r.next() % 2 == 0 ? 1724 : 1719;
    hand_over(c, blade);
    const CreatureRecord* rec = s_.data().creatures.find(uint32_t(c.type));
    if (rec && rec->creature_class == kUndead && c.type != kNamedUndead) return true;
    if (c.type == kGoblin && r.next() % 3 != 0) return true;
    if (r.next() % 4 != 0) f.cast.mark = kBladeDrawn;
    return true;
}

// As far away from the hero again as it stands; by a coin it runs, the undead never do.
void CreatureSpells::step_back(Creature& c, CreatureFight& f, bool undead) {
    double x = 0, y = 0;
    if (!target_point(f, &x, &y)) return;
    ++f.cast.moves;
    f.order_x = f.order_y = 0;
    const bool runs = c_.random().next() % 2 == 0 && !undead;
    s_.brain().order_walk(c, 2.0 * c.x - x, 2.0 * c.y - y, runs ? Stride::Run : Stride::Walk, kSearchWay);
}

// By the shortest way, round whatever stands there. The pace is that of the others (assumption).
void CreatureSpells::come_nearer(Creature& c, CreatureFight& f) {
    double x = 0, y = 0;
    if (!target_point(f, &x, &y) || (c.moving() && casting::dist(f.order_x, f.order_y, x, y) <= 20.0)) return;
    const CreatureRecord* rec = s_.data().creatures.find(uint32_t(c.type));
    const bool runs = Combat::come_on_runs(c_.random(), rec ? rec->creature_class : 0);
    if (!s_.brain().order_walk(c, x, y, runs ? Stride::Run : Stride::Walk, kSearchWay)) return;
    f.order_x = x;
    f.order_y = y;
}

// Something stands between them: along the circle about the hero, up to 30 degrees to either side (0x4DC8B6).
void CreatureSpells::step_aside(Creature& c, CreatureFight& f) {
    double x = 0, y = 0;
    if (!target_point(f, &x, &y)) return;
    f.order_x = f.order_y = 0;
    const double a = (double(c_.random().next() % 61) - 30.0) * kRadians;
    const double dx = c.x - x, dy = c.y - y;
    s_.brain().order_walk(c, x + std::cos(a) * dx - std::sin(a) * dy, y + std::cos(a) * dy + std::sin(a) * dx,
                          Stride::Walk, kSearchWay);
}

}  // namespace sacred::game
