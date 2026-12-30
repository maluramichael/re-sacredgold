// Route command "hunt": down with every foe around a place, and with a named one wherever it is.
#include <cmath>
#include <cstdint>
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

}  // namespace

Autopilot::Step Autopilot::step_hunt(AutopilotView& v, const RouteStep& s) {
    game::GameSession* session = v.session();
    if (!session || !session->has_combat() || v.state() != State::Playing) return Step::Busy;
    const int cx = number(s, 0), cy = number(s, 1), radius = number(s, 2);
    // A fourth value names one he has to kill wherever it is (the leader whose death opens the door).
    // With "!" before the name he leaves that one alone (its death would end the scene too early).
    const std::string who = s.args.size() > 3 ? s.args[3] : "";
    const bool spare = !who.empty() && who[0] == '!';
    const game::Creature* named =
        who.empty() ? nullptr : session->population().find_creature(spare ? who.substr(1) : who);
    const uint32_t spared = spare && named ? named->id : 0;
    if (spare) named = nullptr;
    const game::Hero& h = session->game().hero();
    uint32_t target = 0;
    double best = 1e18;
    for (const game::Creature& c : session->population().creatures()) {
        if (c.gone || c.id == spared || st_.refused.count(c.id) || !session->combat().attackable(c.id)) continue;
        const bool here = cells(c.cell_x(), c.cell_y(), cx, cy) <= radius;
        const bool on_me = engaged(*session, c.id) && cells(c.cell_x(), c.cell_y(), h.cell_x(), h.cell_y()) <= 6;
        // With a named one, whoever he went for that walks off is finished too.
        const bool gone_off =
            !who.empty() && !spare && st_.attempts.count(c.id) && cells(c.cell_x(), c.cell_y(), cx, cy) <= radius + 20;
        const bool sought = st_.phase && named && c.id == named->id;
        if (!here && !on_me && !gone_off && !sought) continue;
        double d = std::hypot(c.x - h.x, c.y - h.y);
        // In a crowd another one is nearest every moment: he finishes the one he has begun with.
        if (c.id == foe_ && frames_ >= foe_leave_until_ && cells(c.cell_x(), c.cell_y(), h.cell_x(), h.cell_y()) <= 3)
            d = 0;
        // Whoever strikes a friend comes first: the abbess dies beside him while he brings down his own foes.
        if (!fights_friend(*session, c.id)) d += kFriendFirst;
        if (d < best) best = d, target = c.id;
    }
    if (target) {
        st_.quiet = 0;
        const game::Creature* c = creature_by_id(*session, target);
        const game::HeroFight& hf = session->combat().hero();
        const bool close_by = cells(c->cell_x(), c->cell_y(), h.cell_x(), h.cell_y()) <= 6;
        if (session->combat().arts().playing() && close_by) {  // eine Kunst wird gespielt: nichts dazwischen klicken
                                                               // (geht er noch hin, gibt ein Klick sie auf)
            cooldown_ = 10;
            return Step::Busy;
        }
        if (close_by && frames_ < foe_leave_until_) {  // his blows did not land: goes around him, a side at a time
            static const int sides[4][2] = {{3, 0}, {0, 3}, {-3, 0}, {0, -3}};
            const int* side = sides[foe_side_ % 4];
            walk_click(v, c->cell_x() + side[0], c->cell_y() + side[1]);
            cooldown_ = 30;
            return Step::Busy;
        }
        if (close_by && blows_in_vain(*session, target)) return Step::Busy;
        if (close_by && !session->combat().hero_dead() && use_art(v, target)) return Step::Busy;
        if (hf.target == target && hf.phase != game::HeroFight::Phase::Idle) {
            // An approach that ends before a closed door never arrives: after a minute without a step he lets that one
            // be.
            const bool held = hf.phase == game::HeroFight::Phase::Approach && h.x == st_.held_x && h.y == st_.held_y;
            st_.held = held ? st_.held + 1 : 0;
            st_.held_x = h.x, st_.held_y = h.y;
            if (st_.held > 240) {
                st_.refused.insert(target);
                say(format("Kreatur %u (Typ %d): er kommt nicht näher", target, c->type));
            }
            cooldown_ = 15;
            return Step::Busy;
        }
        if (cells(c->cell_x(), c->cell_y(), h.cell_x(), h.cell_y()) > 7) {
            // Kommt er in einer Minute nicht hin (hinter Mauern, auf einem anderen Stockwerk), lässt er sie.
            if (++st_.attempts[target] > 120) {
                st_.refused.insert(target);
                say(format("Kreatur %u (Typ %d) bei %d,%d ist nicht zu erreichen", target, c->type, c->cell_x(),
                           c->cell_y()));
            }
            walk_click(v, c->cell_x(), c->cell_y());
            cooldown_ = 30;
            return Step::Busy;
        }
        if (++st_.attempts[target] > 300) {
            st_.refused.insert(target);
            say(format("Kreatur %u (Typ %d) ließ sich nicht besiegen", target, c->type));
        }
        attack_click(v, target);
        cooldown_ = 20;
        return Step::Busy;
    }
    if (cells(h.cell_x(), h.cell_y(), cx, cy) > 4) {
        // A blow beside a portal can put him on it: the way back is the one next to him.
        game::CellPos to{cx, cy, h.floor};
        const interact::Interaction* in = v.interaction();
        st_.onto = in && cells(h.cell_x(), h.cell_y(), cx, cy) > 100 &&
                   MarchDoors(*session, *in).portal_near(h.cell(), kPortalReach, to);
        walk_click(v, to.x, to.y);
        cooldown_ = 30;
        return Step::Busy;
    }
    if (session->combat().arts().playing()) return Step::Busy;  // die letzte Kunst erst ausspielen
    if (++st_.quiet <= 90) return Step::Busy;
    // The hunt does not end while the named one lives: from here on he is sought wherever he is (st_.phase).
    if (!named || st_.phase || !session->combat().attackable(named->id)) return Step::Done;
    st_.phase = 1;
    return Step::Busy;
}

}  // namespace sacred::flow
