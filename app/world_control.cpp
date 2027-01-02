#include "world_control.h"

#include "combat_view.h"
#include "core/log.h"
#include "game/arts.h"
#include "game/combat.h"
#include "game/coords.h"
#include "game/game.h"
#include "game/horses.h"
#include "hud/hero_item_sink.h"
#include "interact/interaction.h"
#include "interact_view.h"
#include "portal_view.h"

namespace sacred {
namespace {

// A press shorter than this is a click; held longer it steers and orders again at the interval.
constexpr double kHoldSeconds = 0.4;
constexpr double kReorderSeconds = 0.1;

game::Gait gait_of(const WorldPointer& at) {
    return at.walk ? game::Gait::Walk : game::Gait::Run;
}

std::optional<game::CellPos> cell_at(const WorldTargets& on, double x, double y) {
    game::CellPos c;
    if (!game::screen_to_cell(on.session.terrain(), on.view, x, y, on.session.game().hero().floor, c)) return {};
    return c;
}

game::WayPoint point_in(const WorldTargets& on, const WorldPointer& at, const game::CellPos& c) {
    game::WayPoint to;
    game::click_point(on.view, at.x, at.y, c, to.x, to.y);
    return to;
}

// A window of the interaction is open: the world takes no order.
bool window_blocks(const interact::Interaction* in) {
    return in && (in->blocks_world() || in->trading() || in->smithing() || in->mastering());
}

// Shift and a click on the own, standing horse: get off (0x6172C0, docs/module-horses.md).
bool on_own_horse(const WorldTargets& on, const WorldPointer& at) {
    game::GameSession& s = on.session;
    if (!at.walk || !s.has_horses() || !s.horses().riding() || s.game().hero().anim != game::Gait::Stand) return false;
    for (const scene::ActorHit& h : on.hits)
        if (h.kind == scene::ActorHit::Hero && at.x >= h.x0 && at.x <= h.x1 && at.y >= h.y0 && at.y <= h.y1)
            return true;
    return false;
}

// Ctrl and a click: strike from the spot (0x52EE90), at the creature or in the direction.
bool strike_on_the_spot(const WorldTargets& on, const WorldPointer& at, uint32_t enemy) {
    const std::optional<game::CellPos> c = cell_at(on, at.x, at.y);
    if (!c) return false;
    const game::WayPoint to = point_in(on, at, *c);
    log_line("Klick %.0f,%.0f -> Schlag von der Stelle, Kreatur %u", at.x, at.y, enemy);
    return on.session.combat().attack_here(to.x, to.y, enemy);
}

// true: the key of a slot asks for the art at once.
bool choose_art(game::GameSession& s, const ArtKeys& keys) {
    bool cast = false;
    for (int i = 0; i < 5 && s.has_character(); ++i)
        if (keys.pressed(KeyAction(int(KeyAction::Art1) + i)) && i < game::art_slot_count(s.character())) {
            s.character().art_bar().selected = i;
            cast = cast || keys.quick_cast;
        }
    return cast;
}

}  // namespace

void WorldControl::throw_item(const WorldTargets& on, double x, double y) {
    game::GameSession& s = on.session;
    const std::optional<game::CellPos> cell = cell_at(on, x, y);
    const uint32_t foe = on.combat_view.pick_drawn(s, on.hits, float(x), float(y));
    constexpr bool kItemsFirst = false;
    if (foe || on.interact_view
                   .pick(*on.interaction, s, on.hits, float(x), float(y), cell ? &*cell : nullptr, foe, kItemsFirst)
                   .valid())
        return;
    double ux = 0, uy = 0;
    game::px_to_units(on.view.world_x(x), on.view.world_y(y), ux, uy);
    if (hud::throw_held(s.character().inventory(), *on.interaction, ux, uy)) log_line("Klick %.0f,%.0f -> Wurf", x, y);
}

void WorldControl::mouse(const WorldTargets& on, const WorldPointer& at, double now, double dt) {
    const bool left = at.left && at.x >= 0;
    if (left && !prev_left_) {
        press(on, at, now);
    } else if (left && !press_on_ui_ && now - press_time_ > kHoldSeconds) {
        hold(on, at, dt);
    } else if (!left && prev_left_) {
        // After a short click the original orders once more at the release, to the point the pointer means then
        // (measured, S8); a held button ends with the release.
        if (walk_press_ && now - press_time_ <= kHoldSeconds && at.x >= 0 && !at.over_ui)
            click(on, at);
        else
            on.session.game().release();
    }
    prev_left_ = left;
    if (on.session.has_combat()) on.session.combat().set_held(left && attack_press_ && !press_on_ui_);
}

void WorldControl::press(const WorldTargets& on, const WorldPointer& at, double now) {
    press_time_ = now;
    reorder_ = 0;
    attack_press_ = false;
    walk_press_ = false;
    press_on_ui_ = at.over_ui || at.click_used || at.over_menu ||
                   (on.interaction && on.portal_view.over(*on.interaction, float(at.x), float(at.y)));
    // In cinema mode the world takes no mouse (0x6172ED).
    if (at.manual && on.session.host().cinema()) press_on_ui_ = true;
    if (!press_on_ui_) click(on, at);
}

void WorldControl::hold(const WorldTargets& on, const WorldPointer& at, double dt) {
    if (on.interaction && on.interaction->pending() != interact::ActionKind::None) return;
    if (window_blocks(on.interaction)) return;
    reorder_ -= dt;
    if (reorder_ > 0) return;
    reorder_ = kReorderSeconds;
    game::GameSession& s = on.session;
    if (attack_press_) {
        if (!stays_on_foe(on, at)) click(on, at);
    } else if (!s.has_combat() ||
               (!s.combat().hero_dead() && s.combat().hero().phase != game::HeroFight::Phase::Strike)) {
        // Held: straight in the direction of the pointer (0x4FB7E0), no longer to a cell.
        const game::WayPoint to = game::held_point(s.game().hero(), on.view.world_x(at.x) - on.view.cam_x,
                                                   on.view.world_y(at.y) - on.view.cam_y);
        s.game().steer(to.x, to.y, gait_of(at));
    }
}

// Held on a foe the attack stays with it when the pointer slides onto the ground (seen in the original: it strikes on).
bool WorldControl::stays_on_foe(const WorldTargets& on, const WorldPointer& at) const {
    if (at.on_the_spot || !on.session.has_combat() || !on.session.combat().hero().target) return false;
    return !on.combat_view.pick(on.session, on.hits, on.view, float(at.x), float(at.y));
}

bool WorldControl::click(const WorldTargets& on, const WorldPointer& at) {
    game::GameSession& s = on.session;
    if (s.has_combat()) s.combat().arts().cancel_order();  // a left click gives up an art that waits
    if (on_own_horse(on, at)) {
        log_line("Klick %.0f,%.0f -> absteigen", at.x, at.y);
        return s.horses().dismount();
    }
    const std::optional<game::CellPos> cell = cell_at(on, at.x, at.y);
    if (on.interaction) return click_interaction(on, at, cell);
    return click_foe(on, at) || walk_to(on, at, cell);
}

bool WorldControl::click_interaction(const WorldTargets& on, const WorldPointer& at,
                                     const std::optional<game::CellPos>& cell) {
    interact::Interaction& in = *on.interaction;
    const float mx = float(at.x), my = float(at.y);
    const game::CellPos* c = cell ? &*cell : nullptr;
    // A window is open: the hero acts on no click into the world (OpenSacred, seen in the original).
    if (in.blocks_world() || on.portal_view.over(in, mx, my)) return false;
    if (at.on_the_spot && click_foe(on, at)) return true;  // ctrl attacks, it does not talk or pick up
    const uint32_t foe = on.combat_view.pick_drawn(on.session, on.hits, mx, my);
    const InteractHover h = on.interact_view.pick(in, on.session, on.hits, mx, my, c, foe, at.items_first);
    if (h.valid() && on.interact_view.click(in, h)) {
        log_line("Klick %.0f,%.0f -> %s %u", at.x, at.y, h.kind == scene::ActorHit::Creature ? "Kreatur" : "Objekt",
                 h.id);
        return true;
    }
    if (!at.on_the_spot && click_foe(on, at)) return true;
    if (const uint32_t gate = on.portal_view.pick_gate(mx, my)) {
        press_on_ui_ = true;  // held it must not walk on towards the pointer: that is over the gate
        return in.click_gate(gate);
    }
    // Click areas of the scripts; without walk_press_, else the function would run again at the release.
    if (in.click_event_at(on.view, at.x, at.y, c)) return true;
    return walk_to(on, at, cell);
}

// The fight (docs/module-combat.md): the creature under the pointer, otherwise the click gives up the attack.
// true: the click is used up (attack, or the hero lies dead).
bool WorldControl::click_foe(const WorldTargets& on, const WorldPointer& at) {
    if (!on.session.has_combat()) return false;
    game::Combat& cb = on.session.combat();
    if (cb.hero_dead()) return true;
    const uint32_t enemy = on.combat_view.pick(on.session, on.hits, on.view, float(at.x), float(at.y));
    if (at.on_the_spot) return strike_on_the_spot(on, at, enemy);
    if (enemy && cb.attack(enemy)) {
        attack_press_ = true;
        log_line("Klick %.0f,%.0f -> Angriff auf Kreatur %u", at.x, at.y, enemy);
        return true;
    }
    cb.cut_for_walk();
    return false;
}

bool WorldControl::walk_to(const WorldTargets& on, const WorldPointer& at, const std::optional<game::CellPos>& cell) {
    if (!cell) return false;
    const game::CellPos& c = *cell;
    const game::WayPoint to = point_in(on, at, c);
    walk_press_ = on.interaction ? on.interaction->click_cell(c, &to, gait_of(at))
                                 : on.session.game().walk_to(to.x, to.y, c.floor, gait_of(at));
    log_line("Klick %.0f,%.0f -> Zelle %d,%d Ebene %d: %s", at.x, at.y, c.x, c.y, c.floor,
             walk_press_ ? "Weg" : "kein Weg");
    return walk_press_;
}

void WorldControl::cast_art(const WorldTargets& on, const WorldPointer& at, bool right_click, const ArtKeys& keys) {
    game::GameSession& s = on.session;
    const bool by_key = keys.active && choose_art(s, keys);
    if (!right_click && !by_key) return;
    if (!s.has_combat() || at.over_ui || at.click_used || at.x < 0 || window_blocks(on.interaction)) return;
    const uint32_t foe = on.combat_view.pick(s, on.hits, on.view, float(at.x), float(at.y));
    const game::Hero& hero = s.game().hero();
    double x = hero.x, y = hero.y;
    if (const std::optional<game::CellPos> c = cell_at(on, at.x, at.y)) {
        x = game::cell_center_units(c->x);
        y = game::cell_center_units(c->y);
    }
    const game::ArtOrder o = s.combat().arts().order(foe, x, y, hero.floor);
    log_line("Kampfkunst auf %u: %s", foe, game::art_order_name(o));
}

}  // namespace sacred
