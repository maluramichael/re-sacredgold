// What the player's orders do around an art: the way to its distance with the step back from a target too close
// (0x4FD0F0, "KiSpMove"), a walk that cuts a playing art (0x52EE6B) and a click that takes over after the act.
// docs/combat/kampfkuenste.md "Ablauf".
#include <cmath>

#include "game/arts.h"
#include "game/combat.h"
#include "game/game.h"
#include "game/horses.h"
#include "game/path.h"
#include "game/session.h"
#include "game/terrain.h"

namespace sacred::game {
namespace {

// At the order the art is made within 10 of its distance (120 in the saddle), on the way from 35 short of it to 30
// beyond (0x4FDB3F, 0x4FDB8A).
constexpr double kAtOrder = 10.0, kAtOrderMounted = 120.0, kShort = 35.0, kBeyond = 30.0;
// The points the step back tries: 16 at the order, i * 22.5, and 8 on the way, +-k * 45. The exe hands these to the
// FPU's cosine and sine as radians (0x891054), so the directions are not the sixteenths they look like.
constexpr int kOrderTries = 16, kWayTries = 8;
constexpr double kOrderTurn = 22.5, kWayTurn = 45.0;
// A tick of the world between two looks on the way.
constexpr double kLook = 0.1;

double gap(const Hero& h, const Creature& t) {
    return std::hypot(h.x - t.x, h.y - t.y);
}

}  // namespace

std::optional<CellPos> HeroArts::step_back_point(const Creature& t, StepBack when) const {
    const bool on_the_way = when == StepBack::OnTheWay;  // then the turns go to both sides in turn
    const int tries = on_the_way ? kWayTries : kOrderTries;
    const double step = on_the_way ? kWayTurn : kOrderTurn;
    const Hero& h = s_.game().hero();
    const double d = gap(h, t);
    const double vx = d > 0 ? (h.x - t.x) / d * action_.distance : 0.0;
    const double vy = d > 0 ? (h.y - t.y) / d * action_.distance : 0.0;
    for (int i = 0; i < tries; ++i) {
        const double a = (on_the_way && i % 2 == 0 ? -1.0 : 1.0) * i * step;
        const CellPos c{unit_to_cell(t.x + vx * std::cos(a) - vy * std::sin(a)),
                        unit_to_cell(t.y + vx * std::sin(a) + vy * std::cos(a)), t.floor};
        if (s_.terrain().walkable(c.x, c.y, c.floor) &&
            straight_line(s_.terrain(), h.cell(), CellPos{c.x, c.y, -1}, nullptr))
            return c;
    }
    return std::nullopt;
}

bool HeroArts::start_step_back(const Creature& t, StepBack when) {
    const std::optional<CellPos> to = step_back_point(t, when);
    if (!to || !s_.game().walk_to_cell(*to)) return false;
    action_.stepping = true;
    return true;
}

ArtOrder HeroArts::approach(const Creature& t) {
    Game& g = s_.game();
    const Hero& h = g.hero();
    const bool rider = s_.has_horses() && s_.horses().riding();
    const double slack = rider ? kAtOrderMounted : kAtOrder;
    const double d = gap(h, t), want = action_.distance;
    const bool here = t.floor == h.floor;
    // A bow is never too close (the exe takes the distance as 0 for it).
    if (here && d <= want + slack && (d >= want - slack || c_.hero_ranged())) return ArtOrder::Started;
    action_.approaching = true;
    action_.repath = kLook;
    const bool too_close = here && d < want;
    if (too_close ? !start_step_back(t, StepBack::AtOrder) : !g.walk_to(t.x, t.y, t.floor)) {
        g.stop();
        finish();
        return ArtOrder::Refused;
    }
    g.walk_backwards(action_.stepping && !rider);  // a rider's horse does not walk backwards
    return ArtOrder::Walking;
}

void HeroArts::walk_to_action(double dt) {
    Game& g = s_.game();
    const Hero& h = g.hero();
    const Creature* t = c_.creature(action_.target);
    if (!t || !alive(action_.target)) {
        g.walk_backwards(false);
        finish();
        return;
    }
    const double d = gap(h, *t), want = action_.distance;
    const bool here = t->floor == h.floor, beyond = !here || d > want + kBeyond;
    const bool close = !beyond && d < want - kShort && !c_.hero_ranged();
    // In the band it is made at once; so is a step back whose walk has ended, at whatever distance.
    if ((!beyond && !close) || (action_.stepping && !beyond && h.gait == Gait::Stand)) {
        begin(false);
        return;
    }
    action_.repath -= dt;
    const bool turn = beyond == action_.stepping || close != action_.stepping;  // the way's direction is wrong
    // As with a blow (Combat::update_hero): walking to a foe that stands still needs no new order.
    const bool moved = t->x != action_.sought_x || t->y != action_.sought_y;
    if ((action_.repath > 0 || (beyond && !moved)) && h.gait != Gait::Stand && !turn) return;
    action_.repath = beyond ? 0.3 : kLook;
    if (close) {
        // None found: the way under way goes on, and standing still it makes the art where it is.
        if (!start_step_back(*t, StepBack::OnTheWay) && h.gait == Gait::Stand) begin(false);
    } else {
        action_.stepping = false;
        action_.sought_x = t->x, action_.sought_y = t->y;
        if (!g.walk_to(t->x, t->y, t->floor)) finish();
    }
    const bool rider = s_.has_horses() && s_.horses().riding();
    g.walk_backwards(action_.stepping && !rider);
}

// ---- Clicks ---------------------------------------------------------------------------------------------------------

void HeroArts::cancel_order() {
    end_combo();  // a walk the player orders ends the combo (0x542C6A)
    if (action_.id && action_.approaching) {
        s_.game().walk_backwards(false);
        finish();
    }
}

namespace {

// +0x200 bit 0x10: the jumps until they land, the Vampiress's change until she changed, the backbreaker, the
// Seraphim's two weapon boons and the Daemon's charge and flight to their end, the bite and the flamethrower from
// their act. Any other art is cut by a walk at any time.
bool holds_the_hero(int id, bool acted) {
    switch (id) {
        case 1003:
        case 1017:
        case 1010:
        case 1018:
        case 1019:
        case 1091:
        case 1094:
            return true;
        case 1022:
        case 1023:
            return !acted;
        case 1030:
        case 1085:
            return acted;
        default:
            return false;
    }
}

// The executors that let a click in after the act (+0x2B8 bit 8): the hard hit, the attack, the kicks, the thrown
// weapon, the jumps and the Vampiress's arts. The others hold it to their end.
bool takes_clicks(int id, ArtStyle style) {
    const bool vampiress = (id >= 1022 && id <= 1041) || (id >= 1073 && id <= 1076);
    return vampiress || id == 1013 || style == ArtStyle::Hardhit || style == ArtStyle::Flurry ||
           style == ArtStyle::Kick || style == ArtStyle::Jump || style == ArtStyle::Shot;
}

}  // namespace

bool HeroArts::holds_hero() const {
    if (!playing() || action_.style == ArtStyle::Shot) return false;
    return action_.fly >= 0 || holds_the_hero(action_.id, action_.acted);
}

bool HeroArts::cut_by_walk() {
    // run() keeps the hero standing, so a gait here is an order given since the last frame.
    if (s_.game().hero().gait == Gait::Stand) return false;
    if (holds_hero()) return false;  // run() stops him again
    finish();
    end_combo();
    return true;
}

void HeroArts::take_click(bool world_tick) {
    if (!world_tick || !action_.id || !action_.acted) return;
    // The act's tick, the one that lets go, the one that takes the click.
    if (++action_.after_act >= 3 && c_.hero_.target && takes_clicks(action_.id, action_.style)) finish();
}

}  // namespace sacred::game
