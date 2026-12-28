// The running part of the combat arts in a saved game (docs/combat/kampfkuenste.md "Saving"): the original's save
// keeps the hero's art in progress, its effects, areas and shots in flight (0x602300, 0x7CC3B0), so ours does too.
// Each struct has one list of its fields that both writing and reading walk.
#include <map>
#include <vector>

#include "game/arts.h"
#include "game/combat.h"
#include "game/creature_spells.h"
#include "game/hero_character.h"
#include "game/save_io.h"
#include "game/session.h"

namespace sacred::game {
namespace {

// A damaged save must not ask for memory without end.
constexpr size_t kMinEntry = 4;

struct Out {
    SaveWriter& w;
    void operator()(const bool& v) { w.boolean(v); }
    void operator()(const uint8_t& v) { w.u8(v); }
    void operator()(const uint16_t& v) { w.u16(v); }
    void operator()(const int& v) { w.i32(v); }
    void operator()(const uint32_t& v) { w.u32(v); }
    void operator()(const uint64_t& v) { w.u64(v); }
    void operator()(const float& v) { w.f32(v); }
    void operator()(const double& v) { w.f64(v); }
    void operator()(const ArtStyle& v) { w.u8(uint8_t(v)); }
};

struct In {
    SaveReader& r;
    void operator()(bool& v) { v = r.boolean(); }
    void operator()(uint8_t& v) { v = r.u8(); }
    void operator()(uint16_t& v) { v = r.u16(); }
    void operator()(int& v) { v = r.i32(); }
    void operator()(uint32_t& v) { v = r.u32(); }
    void operator()(uint64_t& v) { v = r.u64(); }
    void operator()(float& v) { v = r.f32(); }
    void operator()(double& v) { v = r.f64(); }
    void operator()(ArtStyle& v) {
        const uint8_t s = r.u8();
        if (s > uint8_t(ArtStyle::Special)) throw std::runtime_error("Unknown art style in the saved game");
        v = ArtStyle(s);
    }
};

template <class IO, class... T>
void all(IO& io, T&... v) {
    (io(v), ...);
}

template <class IO, class T, size_t N>
void items(IO& io, T (&v)[N]) {
    for (size_t i = 0; i < N; ++i) io(v[i]);
}

// A vector or a map with a count in front; `one` handles one entry.
template <class T, class F>
void list(Out& io, const std::vector<T>& v, F&& one) {
    io.w.count(v.size());
    for (const T& x : v) one(x);
}
template <class T, class F>
void list(In& io, std::vector<T>& v, F&& one) {
    v.clear();
    v.resize(io.r.count(kMinEntry));
    for (T& x : v) one(x);
}
template <class T, class F>
void list(Out& io, const std::map<uint32_t, T>& m, F&& one) {
    io.w.count(m.size());
    for (const auto& [id, x] : m) {
        io(id);
        one(x);
    }
}
template <class T, class F>
void list(In& io, std::map<uint32_t, T>& m, F&& one) {
    m.clear();
    for (size_t i = io.r.count(kMinEntry); i > 0; --i) {
        uint32_t id = 0;
        io(id);
        one(m[id]);
    }
}

}  // namespace

// The structs are private to HeroArts, so the walk over them is a member of this friend.
struct ArtsSave {
    template <class IO, class S>
    static void action(IO& io, S& a) {
        all(io, a.id, a.style, a.approaching, a.target, a.px, a.py, a.level, a.distance, a.repath);
        all(io, a.t, a.len, a.rate, a.slot, a.weapon_class, a.n_points, a.next_point);
        all(io, a.acted, a.started_regen, a.last_struck, a.face_x, a.face_y);
        all(io, a.from_x, a.from_y, a.to_x, a.to_y, a.fly, a.aux_id, a.stepping, a.after_act);
        items(io, a.points);
        items(io, a.aux);
    }

    template <class IO, class A>
    static void effects(IO& io, A& arts) {
        list(io, arts.effects_, [&](auto& e) {
            all(io, e.key, e.until, e.from, e.attack, e.defense, e.speed, e.arts_regen, e.health_regen);
            items(io, e.resist);
            all(io, e.level, e.bolts, e.deflect, e.spell_ward, e.arrows, e.strike_value, e.next_strike, e.flags);
            all(io, e.kvalue, e.klast, e.kword, e.kfall, e.kills0);
        });
        list(io, arts.held_,
             [&](auto& h) { all(io, h.calm_until, h.convert_until, h.hold_until, h.slide, h.dx, h.dy); });
        list(io, arts.weak_, [&](auto& w) { all(io, w.key, w.until, w.a0, w.d0, w.a1, w.d1); });
        list(io, arts.dots_, [&](auto& d) {
            all(io, d.id, d.until, d.next);
            items(io, d.damage);
        });
    }

    template <class IO, class A>
    static void places(IO& io, A& arts) {
        list(io, arts.areas_, [&](auto& a) {
            all(io, a.key, a.x, a.y, a.floor, a.follows, a.radius, a.until, a.next, a.only_undead, a.mode, a.index);
            all(io, a.speed, a.born, a.cx, a.cy, a.color, a.cry, a.cry_at, a.once, a.sudden, a.weaken);
            items(io, a.damage);
        });
        list(io, arts.bolts_, [&](auto& b) {
            all(io, b.x, b.y, b.dx, b.dy, b.speed, b.until, b.floor, b.pierces, b.spent, b.hit_sound, b.color);
            all(io, b.rehit, b.next, b.radius, b.knock, b.level, b.strike_factor, b.home, b.art, b.plain);
            items(io, b.damage);
        });
        list(io, arts.zones_, [&](auto& z) {
            all(io, z.x, z.y, z.radius, z.until, z.floor, z.level, z.kind, z.next);
            items(io, z.damage);
        });
    }

    template <class IO, class A>
    static void doings(IO& io, A& arts) {
        list(io, arts.later_, [&](auto& l) {
            all(io, l.at, l.kind, l.x, l.y, l.floor, l.arg, l.key, l.type, l.life, l.follower, l.goal);
        });
        list(io, arts.summons_, [&](auto& s) { all(io, s.id, s.art, s.until, s.follower, s.goal); });
        list(io, arts.kills_seen_, [&](auto& id) { io(id); });
        list(io, arts.souls_seen_, [&](auto& id) { io(id); });
        auto& c = arts.combo_;
        all(io, c.run, c.step, c.mark, c.level, c.target, c.x, c.y, c.floor);
        auto& f = arts.flight_;
        all(io, f.cell.x, f.cell.y, f.cell.floor, f.count, f.drain, f.next_drain);
    }

    // The weapon of 1013 in the air: of its stats only the damage differs from the hero's.
    template <class IO, class A>
    static void thrown(IO& io, A& arts) {
        auto& f = arts.flying_;
        all(io, f.object, f.type, f.x0, f.y0, f.x1, f.y1, f.t, f.len, f.floor, f.level, f.factor);
        for (int k = 0; k < rules::kDamageKinds; ++k)
            all(io, f.block.damage_min[k], f.block.damage_max[k], f.block.damage_factor[k]);
    }

    // The creatures' side (creature_spells.h): what flies, the stone on the hero, the sprinters' aura.
    template <class IO, class S>
    static void spells(IO& io, S& s) {
        all(io, s.now_, s.held_until_);
        list(io, s.missiles_, [&](auto& m) {
            all(io, m.caster, m.spell, m.level, m.x, m.y, m.dx, m.dy, m.speed, m.radius);
            all(io, m.start, m.until, m.next, m.rehit, m.turn, m.floor, m.harmless);
            items(io, m.damage);
        });
        list(io, s.boosts_, [&](auto& b) { all(io, b.id, b.until, b.attack, b.resist[0]); });
    }

    // Appended later (SAC-6136): the boosts' own factors, what stays on a creature or strikes for an ally, who
    // was summoned by whom.
    template <class IO, class S>
    static void extras(IO& io, S& s) {
        for (auto& b : s.boosts_) {
            all(io, b.defense);
            items(io, b.resist);
        }
        for (auto& m : s.missiles_) all(io, m.follow, m.foes);
        list(io, s.summoned_, [&](auto& p) { all(io, p.first, p.second); });
    }

    // Appended later (SAC-6320): the creatures' weapon arts under way.
    template <class IO, class S>
    static void weapon_arts(IO& io, S& s) {
        for (auto& m : s.missiles_) {
            all(io, m.factor, m.attack);
            items(io, m.thing_low);
            items(io, m.thing_high);
        }
        list(io, s.leaps_, [&](auto& l) { all(io, l.id, l.x0, l.y0, l.x1, l.y1, l.start, l.until, l.harmless); });
    }
    template <class IO, class F>
    static void art_state(IO& io, F& f) {
        auto& c = f.cast;
        all(io, c.mark, c.slot, c.blows, c.volley, c.wanted);
    }

    // Saves from before: a boost had one factor and one resistance for all.
    static void old_boosts(CreatureSpells& s) {
        for (auto& b : s.boosts_) {
            b.defense = b.attack;
            std::fill(std::begin(b.resist) + 1, std::end(b.resist), b.resist[0]);
        }
    }

    // A caster's cast under way and its wait.
    template <class IO, class F>
    static void cast(IO& io, F& f) {
        auto& c = f.cast;
        all(io, c.spell, c.x, c.y, c.floor, c.aid, c.ready, c.stand, c.moves, c.after, f.raised);
    }

    template <class IO, class A>
    static void walk(IO& io, A& arts) {
        all(io, arts.now_, arts.bloodlust_, arts.ran_out_at_, arts.strikes_);
        action(io, arts.action_);
        effects(io, arts);
        places(io, arts);
        doings(io, arts);
    }
};

void HeroArts::save(SaveWriter& w) const {
    Out io{w};
    ArtsSave::walk(io, *this);
    ArtsSave::thrown(io, *this);
    ArtsSave::spells(io, c_.spells());
    std::vector<uint32_t> casters;
    for (const Creature& c : s_.population().creatures())
        if (const CreatureFight* f = c_.fight(c.id); f && (f->cast.spell || f->cast.ready > 0 || f->raised))
            casters.push_back(c.id);
    list(io, casters, [&](uint32_t id) {
        io(id);
        ArtsSave::cast(io, *c_.fight(id));
    });
    // Appended later: the confusion of art 18.
    std::vector<uint32_t> confused;
    for (const auto& [id, h] : held_)
        if (now_ < h.confused_until) confused.push_back(id);
    list(io, confused, [&](uint32_t id) {
        io(id);
        io(held_.at(id).confused_until);
    });
    // Appended later: the Wood Elf's changelings, who must come back as what they were.
    std::vector<uint32_t> changed;
    for (const auto& [id, h] : held_)
        if (h.changed_until > 0) changed.push_back(id);
    list(io, changed, [&](uint32_t id) {
        io(id);
        const Held& h = held_.at(id);
        all(io, h.changed_until, h.real_type, h.real_flags);
    });
    ArtsSave::extras(io, c_.spells());
    ArtsSave::weapon_arts(io, c_.spells());
    std::vector<uint32_t> artists;
    for (const Creature& c : s_.population().creatures())
        if (const CreatureFight* f = c_.fight(c.id);
            f && (f->cast.mark || f->cast.volley || f->cast.wanted || (f->cast.spell && f->cast.slot)))
            artists.push_back(c.id);
    list(io, artists, [&](uint32_t id) {
        io(id);
        ArtsSave::art_state(io, *c_.fight(id));
    });
}

void HeroArts::load(SaveReader& r) {
    In io{r};
    ArtsSave::walk(io, *this);
    flying_.block = hero().block();
    ArtsSave::thrown(io, *this);
    ArtsSave::spells(io, c_.spells());
    for (size_t i = r.count(kMinEntry); i > 0; --i) {
        uint32_t id = 0;
        io(id);
        CreatureFight gone;  // of a creature that is not there: read and dropped
        CreatureFight* f = c_.ensure(id);
        ArtsSave::cast(io, f ? *f : gone);
    }
    if (r.remaining() != 0)  // saves from before have nothing here
        for (size_t i = r.count(kMinEntry); i > 0; --i) {
            uint32_t id = 0;
            io(id);
            io(held_[id].confused_until);
        }
    if (r.remaining() != 0)
        for (size_t i = r.count(kMinEntry); i > 0; --i) {
            uint32_t id = 0;
            io(id);
            Held& h = held_[id];
            all(io, h.changed_until, h.real_type, h.real_flags);
        }
    if (r.remaining() != 0)
        ArtsSave::extras(io, c_.spells());
    else
        ArtsSave::old_boosts(c_.spells());
    if (r.remaining() != 0) {
        ArtsSave::weapon_arts(io, c_.spells());
        for (size_t i = r.count(kMinEntry); i > 0; --i) {
            uint32_t id = 0;
            io(id);
            CreatureFight gone;
            CreatureFight* f = c_.ensure(id);
            ArtsSave::art_state(io, f ? *f : gone);
        }
    }
    apply_boost();  // what the effects lay on the hero, and the flight
}

}  // namespace sacred::game
