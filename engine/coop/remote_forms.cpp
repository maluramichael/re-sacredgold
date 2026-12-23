#include "coop/remote_forms.h"

#include <algorithm>
#include <utility>

#include "game/form_change.h"
#include "game/game.h"
#include "game/hero_character.h"
#include "game/terrain.h"
#include "rules/types.h"
#include "scene/scene_outfit.h"

namespace sacred::coop {
namespace {

using Change = net::FormChange;

uint16_t to_ms(double seconds) {
    return uint16_t(std::clamp(seconds * 1000.0, 0.0, 65535.0));
}

int floor_of(const net::HeroNetState& st) {
    // NOLINTNEXTLINE(bugprone-signed-char-misuse): the floor is a number with a sign, not a character.
    return st.floor;
}

}  // namespace

net::HeroNetState hero_state(const game::GameSession& s) {
    const game::Hero& h = s.game().hero();
    net::HeroNetState st;
    st.x = float(h.x);
    st.y = float(h.y);
    st.floor = int8_t(h.floor);
    st.gait = uint8_t(h.gait);
    st.heading = net::heading_from_dir(h.dir_x, h.dir_y);
    if (!s.has_combat()) return st;
    static_assert(int(game::FormClock::Change::RanOut) == int(Change::RanOut) &&
                      int(game::FormClock::Change::ToDay) == int(Change::ToDay),
                  "the same numbers in the game and on the wire");
    const game::FormClock c = s.combat().arts().form_clock();
    st.form = uint8_t(s.combat().hero_type());
    st.change = Change(uint8_t(c.change));
    st.change_ms = to_ms(c.t);
    st.change_ms_len = to_ms(c.len);
    return st;
}

net::HeroLook hero_look(const game::GameSession& s) {
    static_assert(net::kLookSlots == size_t(kOutfitSlots), "slots on the wire and of the outfit");
    net::HeroLook look;
    if (s.has_character()) look.worn = scene::worn_slots(s.character().inventory());
    return look;
}

uint32_t shown_type(uint32_t hero_class, const net::HeroNetState& st) {
    return hero_class == rules::kVampiressDay && st.form == rules::kVampiressNight ? uint32_t(rules::kVampiressNight)
                                                                                   : hero_class;
}

double change_part(const net::HeroNetState& st) {
    if ((st.change != Change::ToNight && st.change != Change::ToDay) || st.change_ms_len == 0) return -1;
    return (std::min)(1.0, double(st.change_ms) / st.change_ms_len);
}

void RemoteForms::begin() {
    visuals_.clear();
    for (auto& kv : seen_) kv.second.named = false;
}

void RemoteForms::hero(game::GameSession& s, uint8_t player, uint32_t hero_class, const net::HeroNetState& st) {
    if (hero_class != rules::kVampiressDay) return;
    const uint32_t type = shown_type(hero_class, st);
    const auto [it, fresh] = seen_.try_emplace(player);
    Seen& was = it->second;
    if (!fresh) {  // who joins later sees the form, not the change that led to it
        if (st.change == Change::ToNight && was.change != Change::ToNight) sound(game::kChangeSound, st);
        if (type != was.type) changed(s, type, st);
    }
    was = Seen{type, st.change, true};
    if (st.change != Change::ToNight || type == rules::kVampiressNight) return;
    const game::FormClock clock{game::FormClock::Change::ToNight, st.change_ms / 1000.0, st.change_ms_len / 1000.0};
    for (game::ArtVisual v : game::change_comets(st.x, st.y, floor_of(st), clock)) {
        v.height = s.terrain().stand_height(v.x, v.y, v.floor) + v.lift;
        visuals_.push_back(v);
    }
}

void RemoteForms::end() {
    for (auto it = seen_.begin(); it != seen_.end();) it = it->second.named ? std::next(it) : seen_.erase(it);
}

// Without a change that explains it (her death, a gap in the connection) the form changes silently.
void RemoteForms::changed(game::GameSession& s, uint32_t type, const net::HeroNetState& st) {
    if (st.change == Change::None) return;
    game::ArtFx e;
    if (st.change == Change::RanOut) {
        e = game::ran_out_fx(st.x, st.y, floor_of(st));
        sound(game::kRanOutSound, st);
    } else {
        e.art = game::kChangeArt;
        e.role = game::ArtFx::Role::Self;
        e.x = st.x;
        e.y = st.y;
        e.floor = floor_of(st);
        e.radius = game::kChangeRadius;
        e.color = type == rules::kVampiressNight ? game::kToNightColor : game::kToDayColor;
    }
    e.height = s.terrain().stand_height(e.x, e.y, e.floor);
    fx_.push_back(e);
}

void RemoteForms::sound(uint16_t id, const net::HeroNetState& st) {
    game::CombatEvent e;
    e.kind = game::CombatEvent::Kind::Art;
    e.amount = game::kChangeArt;
    e.x = st.x;
    e.y = st.y;
    e.floor = floor_of(st);
    e.sound = id;
    sounds_.push_back(e);
}

std::vector<game::ArtFx> RemoteForms::take_fx() {
    return std::exchange(fx_, {});
}

std::vector<game::CombatEvent> RemoteForms::take_sounds() {
    return std::exchange(sounds_, {});
}

}  // namespace sacred::coop
