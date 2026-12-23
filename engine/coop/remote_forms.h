#pragma once
// The form of the other players' heroes (docs/combat/nachtform.md, docs/net/protokoll.md): what the own hero tells
// about herself, and what the others see and hear when a Vampiress changes. An engine only gets her present form and
// the clock of the change (net::HeroNetState), everything it shows follows from these.
#include <cstdint>
#include <map>
#include <vector>

#include "game/arts.h"
#include "game/combat.h"
#include "game/session.h"
#include "net/protocol.h"

namespace sacred::coop {

// Place, gait and form of the own hero, and what she wears.
net::HeroNetState hero_state(const game::GameSession& s);
net::HeroLook hero_look(const game::GameSession& s);

// Creature type of a player's hero: the class, or the night form of the Vampiress. No other class has a second form,
// whatever a player sends.
uint32_t shown_type(uint32_t hero_class, const net::HeroNetState& st);

// How far into the motion of a change she is, 0 to 1; negative without one.
double change_part(const net::HeroNetState& st);

class RemoteForms {
public:
    // Once a frame: begin, every hero that has a state, end (forgets who was not named).
    void begin();
    void hero(game::GameSession& s, uint8_t player, uint32_t hero_class, const net::HeroNetState& st);
    void end();

    // Balls of light of the changes that run, for scene::ArtEffects.
    const std::vector<game::ArtVisual>& visuals() const { return visuals_; }
    // What happened since the last call: effects at a place, and sounds.
    std::vector<game::ArtFx> take_fx();
    std::vector<game::CombatEvent> take_sounds();

private:
    struct Seen {
        uint32_t type = 0;
        net::FormChange change = net::FormChange::None;
        bool named = false;
    };
    void changed(game::GameSession& s, uint32_t type, const net::HeroNetState& st);
    void sound(uint16_t id, const net::HeroNetState& st);

    std::map<uint8_t, Seen> seen_;
    std::vector<game::ArtVisual> visuals_;
    std::vector<game::ArtFx> fx_;
    std::vector<game::CombatEvent> sounds_;
};

}  // namespace sacred::coop
