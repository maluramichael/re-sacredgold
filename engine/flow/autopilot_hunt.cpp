// Route command "hunt": down with every foe around a place, and with a named one wherever it is.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <string>

#include "flow/autopilot.h"
#include "flow/autopilot_march.h"
#include "flow/autopilot_sight.h"
#include "flow/autopilot_text.h"
#include "game/arts.h"
#include "game/combat.h"
#include "game/session.h"
#include "interact/interaction.h"

namespace sacred::flow {
namespace {

constexpr double kFriendFirst = 1e6;  // added to the distance of whoever does not strike a friend
constexpr int kSideWalk = 600;        // frames to get to a cell beside the named one, then the next cell
constexpr int kSideClicks = 20;       // so many clicks on him from there, more with a slow weapon
constexpr int kSides[8][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {1, 1}, {-1, 1}, {-1, -1}, {1, -1}};
constexpr int kNamedWait = 7200;  // frames he waits while the named one or a turned one lives and cannot be attacked
constexpr double kApproach = 60;  // seconds of one approach to a foe a few cells away: he only runs to and fro
constexpr int kApproaches = 4;    // so many of them, each from another side, then he lets that one be
constexpr int kStepAside = 180;   // frames he walks to the side in between

bool alive(game::GameSession& s, const game::Creature& c) {
    const game::CreatureFight* f = s.combat().fight(c.id);
    const bool down =
        f && (f->phase == game::CreatureFight::Phase::Dying || f->phase == game::CreatureFight::Phase::Dead);
    return !c.gone && !c.dead && !down;
}

int health_of(game::GameSession& s, uint32_t id) {
    const game::CreatureFight* f = s.combat().fight(id);
    return f ? f->health : 0;
}

}  // namespace

void Autopilot::leave_foe(game::GameSession& s, const game::Creature& c, bool named, const std::string& why) {
    say(format("Kreatur %u (Typ %d) %s", c.id, c.type, why.c_str()));
    if (!named) {
        st_.refused.insert(c.id);
        return;
    }
    st_.side = 0;
    st_.side_since = frames_;
    st_.side_clicks = 0;
    st_.side_health = health_of(s, c.id);
    st_.from_sides = true;
}

Autopilot::Step Autopilot::named_lives(game::GameSession& s, const game::Creature& c, const char* why) {
    fail(format("%s (creature %u, type %d) lives with %d health at %d,%d: %s", c.name.c_str(), c.id, c.type,
                health_of(s, c.id), c.cell_x(), c.cell_y(), why));
    return Step::Failed;
}

Autopilot::Step Autopilot::strike_from_sides(AutopilotView& v, const game::Creature& c) {
    game::GameSession& s = *v.session();
    if (health_of(s, c.id) < st_.side_health) {  // a blow landed: the hunt goes on as usual
        st_.from_sides = false;
        st_.attempts[c.id] = 0;
        return Step::Busy;
    }
    st_.side_health = health_of(s, c.id);
    if (st_.side >= int(std::size(kSides))) return named_lives(s, c, "no blow lands from any cell beside");
    const game::Hero& h = s.game().hero();
    const int cx = c.cell_x() + kSides[st_.side][0], cy = c.cell_y() + kSides[st_.side][1];
    const bool there = h.cell_x() == cx && h.cell_y() == cy;
    const int clicks = (std::max)(kSideClicks, int(30 * s.combat().hero().strike_len));
    const bool too_far = !there && !st_.side_clicks &&
                         (frames_ - st_.side_since > uint64_t(kSideWalk) || !s.terrain().walkable(cx, cy, c.floor));
    if (too_far || st_.side_clicks >= clicks) {
        ++st_.side;
        st_.side_since = frames_;
        st_.side_clicks = 0;
        return Step::Busy;
    }
    if (!there && !st_.side_clicks) {
        walk_click(v, cx, cy);
        cooldown_ = 30;
        return Step::Busy;
    }
    ++st_.side_clicks;
    attack_click(v, c.id);
    cooldown_ = 20;
    return Step::Busy;
}

struct Autopilot::Hunt {
    int x = 0, y = 0, radius = 0;
    bool chase = false;                     // with a named one, whoever he went for that walks off is finished too
    const game::Creature* named = nullptr;  // he has to kill this one wherever it is (its death opens the door)
    uint32_t spared = 0;                    // he leaves this one alone (its death would end the scene too early)
};

uint32_t Autopilot::next_foe(game::GameSession& s, const Hunt& hunt) const {
    const game::Hero& h = s.game().hero();
    uint32_t target = 0;
    double best = 1e18;
    for (const game::Creature& c : s.population().creatures()) {
        if (c.gone || c.id == hunt.spared || st_.refused.count(c.id) || !s.combat().attackable(c.id)) continue;
        const int off = cells(c.cell_x(), c.cell_y(), hunt.x, hunt.y);
        const int away = cells(c.cell_x(), c.cell_y(), h.cell_x(), h.cell_y());
        const bool on_me = engaged(s, c.id) && away <= 6;
        const bool gone_off = hunt.chase && st_.attempts.count(c.id) && off <= hunt.radius + 20;
        const bool sought = st_.phase && hunt.named && c.id == hunt.named->id;
        if (off > hunt.radius && !on_me && !gone_off && !sought) continue;
        double d = std::hypot(c.x - h.x, c.y - h.y);
        // In a crowd another one is nearest every moment: he finishes the one he has begun with.
        if (c.id == foe_ && frames_ >= foe_leave_until_ && away <= 3) d = 0;
        // Whoever strikes a friend comes first: the abbess dies beside him while he brings down his own foes.
        if (!fights_friend(s, c.id)) d += kFriendFirst;
        if (d < best) best = d, target = c.id;
    }
    return target;
}

// A foe turned by Conversion cannot be attacked for a while, but he lives and is a foe again afterwards.
bool Autopilot::turned_foe_near(game::GameSession& s, const Hunt& hunt) const {
    const auto& creatures = s.population().creatures();
    return std::any_of(creatures.begin(), creatures.end(), [&](const game::Creature& c) {
        return c.hostile && c.id != hunt.spared && !st_.refused.count(c.id) && alive(s, c) &&
               s.combat().arts().converted(c.id) && cells(c.cell_x(), c.cell_y(), hunt.x, hunt.y) <= hunt.radius;
    });
}

void Autopilot::watch_blow(game::GameSession& s, const game::Creature& c, bool named) {
    // An approach that ends before a closed door never arrives: after a minute without a step he lets that one be.
    const game::Hero& h = s.game().hero();
    const bool held =
        s.combat().hero().phase == game::HeroFight::Phase::Approach && h.x == st_.held_x && h.y == st_.held_y;
    st_.held = held ? st_.held + 1 : 0;
    st_.held_x = h.x, st_.held_y = h.y;
    if (st_.held > 240) {
        st_.held = 0;
        leave_foe(s, c, named, "er kommt nicht näher");
    } else if (s.combat().hero().phase == game::HeroFight::Phase::Approach &&
               s.combat().hero().phase_time > kApproach) {
        // He moves and still never arrives: his way turns him round at the same corner again and again.
        ++foe_side_;
        foe_leave_until_ = frames_ + kStepAside;
        if (++st_.approaches % kApproaches == 0)
            leave_foe(s, c, named, "is not reached, he runs to and fro");
        else
            say(format("runs to and fro before creature %u (type %d) at %d,%d: tries another side", c.id, c.type,
                       c.cell_x(), c.cell_y()));
    }
    cooldown_ = 15;
}

Autopilot::Step Autopilot::fight_foe(AutopilotView& v, const game::Creature& c, bool named) {
    game::GameSession& s = *v.session();
    if (named && st_.from_sides) return strike_from_sides(v, c);
    const game::Hero& h = s.game().hero();
    const int away = cells(c.cell_x(), c.cell_y(), h.cell_x(), h.cell_y());
    if (away <= 6 || (st_.approaches && frames_ < foe_leave_until_)) {
        if (s.combat().arts().playing()) {  // an art is played: no click in between (on the way there one gives it up)
            cooldown_ = 10;
            return Step::Busy;
        }
        if (frames_ < foe_leave_until_) {  // his blows did not land: goes around him, a side at a time
            static const int sides[4][2] = {{3, 0}, {0, 3}, {-3, 0}, {0, -3}};
            const int* side = sides[foe_side_ % 4];
            walk_click(v, c.cell_x() + side[0], c.cell_y() + side[1]);
            cooldown_ = 30;
            return Step::Busy;
        }
        if (blows_in_vain(s, c.id)) return Step::Busy;
        if (!s.combat().hero_dead() && use_art(v, c.id)) return Step::Busy;
    }
    const game::HeroFight& hf = s.combat().hero();
    if (hf.target == c.id && hf.phase != game::HeroFight::Phase::Idle) {
        watch_blow(s, c, named);
        return Step::Busy;
    }
    int& attempts = st_.attempts[c.id];
    ++attempts;
    if (away > 7) {  // not there within a minute (behind walls, on another floor): he lets that one be
        if (attempts > 120) leave_foe(s, c, named, format("bei %d,%d ist nicht zu erreichen", c.cell_x(), c.cell_y()));
        walk_click(v, c.cell_x(), c.cell_y());
        cooldown_ = 30;
        return Step::Busy;
    }
    if (attempts > 300) leave_foe(s, c, named, "ließ sich nicht besiegen");
    attack_click(v, c.id);
    cooldown_ = 20;
    return Step::Busy;
}

Autopilot::Step Autopilot::step_hunt(AutopilotView& v, const RouteStep& s) {
    game::GameSession* session = v.session();
    if (!session || !session->has_combat() || v.state() != State::Playing) return Step::Busy;
    Hunt hunt{number(s, 0), number(s, 1), number(s, 2)};
    if (s.args.size() > 3) {
        const bool spare = s.args[3][0] == '!';
        const game::Creature* c = session->population().find_creature(s.args[3].substr(spare ? 1 : 0));
        if (spare)
            hunt.spared = c ? c->id : 0;
        else
            hunt.named = c, hunt.chase = true;
    }
    if (const uint32_t target = next_foe(*session, hunt)) {
        st_.quiet = 0;
        return fight_foe(v, *creature_by_id(*session, target), hunt.named && target == hunt.named->id);
    }
    const game::Hero& h = session->game().hero();
    const int off = cells(h.cell_x(), h.cell_y(), hunt.x, hunt.y);
    if (off > 4) {
        // A blow beside a portal can put him on it: the way back is the one next to him.
        game::CellPos to{hunt.x, hunt.y, h.floor};
        const interact::Interaction* in = v.interaction();
        st_.onto = in && off > 100 && MarchDoors(*session, *in).portal_near(h.cell(), kPortalReach, to);
        walk_click(v, to.x, to.y);
        cooldown_ = 30;
        return Step::Busy;
    }
    if (session->combat().arts().playing()) return Step::Busy;  // the last art first
    if (++st_.quiet <= 90) return Step::Busy;
    if (!hunt.named && st_.quiet <= kNamedWait && turned_foe_near(*session, hunt)) return Step::Busy;
    // The hunt does not end while the named one lives: from here on he is sought wherever he is (st_.phase).
    if (!hunt.named || !alive(*session, *hunt.named)) return Step::Done;
    st_.phase = 1;
    if (st_.quiet > kNamedWait) return named_lives(*session, *hunt.named, "nothing to attack");
    return Step::Busy;
}

}  // namespace sacred::flow
