#pragma once
// The mouse in the world of the running game: what a click means (attack, talk, pick up, pass a gate, walk, get off
// the horse), what a held button does, where a held item is thrown and where a combat art goes. The windows take
// their clicks before (hud/hud.h); docs/module-game.md, docs/module-interact.md and docs/module-combat.md.
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "game/session.h"
#include "scene/actor_scene.h"
#include "ui/key_binds.h"

namespace sacred {

class CombatView;
class InteractView;
class PortalView;
namespace interact {
class Interaction;
}

// What a click can hit. Put together for each call, a session does not outlive a load.
struct WorldTargets {
    game::GameSession& session;
    interact::Interaction* interaction;  // nullptr: a click only fights and walks
    const std::vector<scene::ActorHit>& hits;
    const game::View& view;
    const InteractView& interact_view;
    const CombatView& combat_view;
    const PortalView& portal_view;
};

// The pointer and the keys beside it in this frame.
struct WorldPointer {
    double x = -1, y = -1;     // x < 0: outside of the window
    bool left = false;         // the left button is down
    bool walk = false;         // shift: the hero walks
    bool on_the_spot = false;  // ctrl: the click strikes from where the hero stands
    bool items_first = false;  // alt: items go before foes (0x626F1C)
    bool manual = false;       // mouse and keys of the window count
    bool over_ui = false;      // over a window or the bar of the interface
    bool click_used = false;   // the interface took the click
    bool over_menu = false;    // over the internal menu
};

// The keys of the art slots.
struct ArtKeys {
    bool active;      // no line of text and no menu takes the keys
    bool quick_cast;  // the key casts at once instead of only choosing
    std::function<bool(KeyAction)> pressed;
};

class WorldControl {
public:
    // An item on the pointer lands beside the hero; with something under the pointer nothing happens (0x617695).
    // Needs the interaction.
    static void throw_item(const WorldTargets& on, double x, double y);
    // The left button of a frame: press, hold and release. now: seconds of the game.
    void mouse(const WorldTargets& on, const WorldPointer& at, double now, double dt);
    // The keys of the art slots and the right button: the chosen art goes to the creature under the pointer and to
    // the point (game/arts.h).
    static void cast_art(const WorldTargets& on, const WorldPointer& at, bool right_click, const ArtKeys& keys);

private:
    void press(const WorldTargets& on, const WorldPointer& at, double now);
    void hold(const WorldTargets& on, const WorldPointer& at, double dt);
    // They return true when the click had an effect.
    bool click(const WorldTargets& on, const WorldPointer& at);
    bool click_interaction(const WorldTargets& on, const WorldPointer& at, const std::optional<game::CellPos>& cell);
    bool click_foe(const WorldTargets& on, const WorldPointer& at);
    bool walk_to(const WorldTargets& on, const WorldPointer& at, const std::optional<game::CellPos>& cell);
    static bool stays_on_foe(const WorldTargets& on, const WorldPointer& at);

    bool prev_left_ = false;
    double press_time_ = -1;
    double reorder_ = 0;         // seconds until the held button orders again
    bool press_on_ui_ = false;   // the press belongs to a window or a gate: held it does nothing in the world
    bool attack_press_ = false;  // the press has begun an attack (held: strike on)
    bool walk_press_ = false;    // the press has ordered a walk into the world
};

}  // namespace sacred
