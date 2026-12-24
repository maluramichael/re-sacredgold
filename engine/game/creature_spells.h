#pragma once
// The spells of the creatures (docs/combat/creature-spells.md): who casts what and when (0x43C540, 0x4D4E50, 0x4D31C0),
// the act (0x522480, its time 0x521D60) and what then flies at the heroes. Owned by Combat like HeroArts. Only the
// machine that simulates the creature runs a cast; a player of a network game plays the sights from the cast's message
// (show) and takes his hits from the host. Casts under way and what flies are saved with the arts (arts_save.cpp).
#include <cstdint>
#include <functional>
#include <vector>

#include "game/combat.h"

namespace sacred::game {

struct ArtsSave;

// How a creature type fights with spells (the mark at +0x25F, 0x43C540).
enum class CasterKind : uint8_t { None, Low, Mage, Dragon, BigDemon, Prince, Guard, CageOnly, IceElf, GodsChild };
CasterKind caster_kind(int32_t type);
// The motion slot a cast of this spell plays for this type (0x522030).
int cast_slot(int spell, int32_t type);
// The share of the clip left when the spell acts (0x521D60).
double cast_share(int spell);

// One cast as the host tells the players.
struct CreatureCast {
    uint32_t creature = 0;
    int spell = 0;
    int level = 1;
    double x = 0, y = 0;  // the point of the order
    int floor = 0;
    bool harmless = false;  // a player's copy: it is only seen
};

// A point on the ground.
struct SpellAim {
    double x = 0, y = 0;
};

class CreatureSpells {
    friend struct ArtsSave;

public:
    CreatureSpells(Combat& combat, GameSession& session);

    // A decision of an engaged creature on the world's tick. true: it casts, keeps its band or stands, no melee.
    bool decide(Creature& c, CreatureFight& f, double d, int reach);
    // Starts a cast at the point (decide does, and tests).
    void start(Creature& c, CreatureFight& f, int spell, SpellAim at);
    // The act of the running cast.
    void act(Creature& c, CreatureFight& f);
    void tick(double dt);
    void reset();

    // The hero is stone or caged (effect 15, 3 s): he stands, his orders are dropped.
    bool hero_held() const { return now_ < held_until_; }
    // The sprinters' aura is on the creature.
    bool boosted(uint32_t id) const;
    void hold_hero(double seconds);

    // Network: the host tells its casts, the player plays them without damage.
    using CastHook = std::function<void(const CreatureCast& cast)>;
    void set_cast_hook(CastHook f) { cast_hook_ = std::move(f); }
    void show(const CreatureCast& cast);

    size_t flying() const { return missiles_.size(); }

private:
    // A bolt, a homing fire or a spot on the ground: strikes the heroes within radius from start to until.
    struct Missile {
        uint32_t caster = 0;
        int spell = 0;
        int level = 1;  // of the caster
        double x = 0, y = 0, dx = 0, dy = 0, speed = 0, radius = 50;
        double start = 0, until = 0, next = 0;
        double rehit = 0;  // 0: gone after the first hit
        double turn = 0;   // radians per second toward the nearest hero
        int floor = 0;
        float damage[4] = {};   // all zero: the caster's own strike
        bool harmless = false;  // a player's copy
    };
    // Effects 1, 2 and 7 to 10 of the sprinters' aura (72).
    struct Boost {
        uint32_t id = 0;
        double until = 0;
        float factor = 1, resist = 0;
    };
    struct Shown {
        CreatureCast cast;
        double at = 0;
    };

    // The band a caster keeps: nearer than near_after after a cast or farther than far_away it walks, limit times.
    struct Band {
        double near_after = 0, far_away = 0;
        int limit = 0;
    };
    // Where and when a spot on the ground strikes.
    struct Spot {
        double x = 0, y = 0, delay = 0, lasts = 0.05;
    };

    // ---- who and when (creature_casts.cpp) ----
    bool decide_low(Creature& c, CreatureFight& f, double d, int reach);
    bool decide_mage(Creature& c, CreatureFight& f, double d);
    bool decide_demon(Creature& c, CreatureFight& f, double d, int reach);
    bool decide_special(Creature& c, CreatureFight& f, double d, int reach);
    bool cage(Creature& c, CreatureFight& f, double d, int spell);
    bool band(Creature& c, CreatureFight& f, double d, const Band& keep);
    bool run_about(Creature& c, CreatureFight& f, double radius, int stand);
    bool cast_on_hero(Creature& c, CreatureFight& f, int spell);
    int mage_spell(int32_t type) const;
    bool aid(Creature& c, CreatureFight& f);
    bool ready(const CreatureFight& f) const { return now_ >= f.cast.ready; }
    void set_deadline(const Creature& c, CreatureFight& f);
    int hostiles(bool casters_only) const;
    bool target_point(const CreatureFight& f, double* x, double* y) const;

    // ---- what a spell does (creature_spells.cpp) ----
    void release(const CreatureCast& cast);
    void release_missiles(const CreatureCast& cast, const Creature& c, Missile m);
    void release_spots(const CreatureCast& cast, const Creature& c, Missile m);
    void release_fields(const CreatureCast& cast, const Creature& c, Missile m);
    void add_spot(Missile m, const Spot& spot);
    void release_support(const CreatureCast& cast, Creature& c);
    void raise_dead(const Creature& caster);
    void boost_sprinters(const Creature& caster, int level);
    bool strike(const Missile& m, uint32_t hero);  // 0 the own hero, else kRemoteHeroBase + player
    void strike_area(Missile& m);
    bool move(Missile& m, double dt);
    bool hero_point(uint32_t hero, double* x, double* y, int* floor) const;
    std::vector<uint32_t> heroes() const;
    void draw();

    Combat& c_;
    GameSession& s_;
    CastHook cast_hook_;
    std::vector<Missile> missiles_;
    std::vector<Boost> boosts_;
    std::vector<Shown> shown_;
    double now_ = 0, held_until_ = 0;
};

}  // namespace sacred::game
