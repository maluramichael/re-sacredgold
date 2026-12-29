#pragma once
// The spells of the creatures (docs/combat/creature-spells.md): who casts what and when (0x43C540, 0x4D4E50, 0x4D31C0),
// the act (0x522480, its time 0x521D60) and what then flies at the heroes. Owned by Combat like HeroArts. Only the
// machine that simulates the creature runs a cast; a player of a network game plays the sights from the cast's message
// (show) and takes his hits from the host. Casts under way and what flies are saved with the arts (arts_save.cpp).
#include <cstdint>
#include <functional>
#include <string_view>
#include <utility>
#include <vector>

#include "game/combat.h"

namespace sacred::rules {
struct SpellRecord;
}

namespace sacred::game {

struct ArtsSave;

// How a creature type fights with spells or its own special (the mark at +0x25F, 0x43C540).
enum class CasterKind : uint8_t {
    None,
    Low,
    Mage,
    Dragon,
    BigDemon,
    Prince,
    Guard,
    CageOnly,
    IceElf,
    GodsChild,
    IceDruid,
    BlackMage,
    Trapper,
    Sharifa,
    Spider,
    Flower,
    IceChampion,
    MiniMummy,
    Dryad,
    HellGolem,
    Fetzer,
    Queen
};
// Casts without a spell record of their own: the spider's spit, the dragon's breath, the medium spider's shot
// and the giant spider's young. Weapon arts (1018, 1019, 1049, 1052) keep their ids.
constexpr int kSpit = 90, kBreath = 91, kShot = 92, kYoung = 93;
constexpr int kBowShot = 94;    // the plain shot of the dryads and the archers, their own strike
constexpr int kPlainClip = -1;  // CasterState::slot: the motion of an attack
// Is it one of the weapon arts of creature_arts.cpp?
bool creature_art(int spell);
// The chance in percent of a weapon art's roll: base times 20, 60, 80, 100 or 130 % by difficulty (0x4DA90D).
int art_chance(int base, rules::Difficulty d);
// The spell a script's tag 0x67 names (+0x2B6): 0 none, 255 one that is not in the list.
uint8_t scripted_spell(std::string_view name);
// What the bear spell 3 and the goblins' ball summon, by the caster's type; odd picks the second of a pair.
int32_t summoned_type(int32_t caster, bool odd);
CasterKind caster_kind(int32_t type);
// The motion slot a cast of this spell plays for this type (0x522030).
int cast_slot(int spell, int32_t type);
// The share of the clip left when the spell acts (0x521D60).
double cast_share(int spell);

// Shared by the casts' source files.
namespace casting {
bool fights(const CreatureFight& f);
double dist(double ax, double ay, double bx, double by);
void halt(Creature& c);
void face(Creature& c, double x, double y);
// The record's first value divided by value k, without their caps (26, 34, 39), 1 to most.
int count(const rules::SpellRecord& s, int k, int level, int most);
}  // namespace casting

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

    // The hero's magic defence (858, 0x561860) turns this creature's spell aside.
    bool defends(uint32_t caster, int caster_level);
    // The knock back of spell 29: the hero slides away from the caster.
    void knock_hero(uint32_t caster, double units);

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

    // What the mark +0x25F of a type became in the fight.
    enum Mark : uint8_t {
        kUnmarked = 0,
        kBold,       // 0x217
        kCareful,    // 0x21B
        kLanded,     // 0x210: a dryad after her leap
        kBladeDrawn  // an archer who takes a bow again (+0x2B8, bit 0x10)
    };

private:
    static constexpr uint32_t kHeroAid = 0xFFFFFFFFu;  // Sharifa's heal goes to the hero

    // A bolt, a homing fire or a spot on the ground: strikes the heroes within radius from start to until.
    struct Missile {
        uint32_t caster = 0;
        int spell = 0;
        int level = 1;  // of the caster
        double x = 0, y = 0, dx = 0, dy = 0, speed = 0, radius = 50;
        double start = 0, until = 0, next = 0;
        double rehit = 0;  // 0: gone after the first hit; next then marks that it struck
        double turn = 0;   // radians per second toward the nearest hero
        int floor = 0;
        float damage[4] = {};          // all zero: the caster's own strike
        bool harmless = false;         // a player's copy
        uint32_t follow = 0;           // the creature the spot stays on (the fire skin 24)
        bool foes = false;             // an ally's: strikes the hostile creatures, not the heroes
        float factor = 1, attack = 1;  // a weapon art's, on the caster's own strike
        // The damage of a thrown thing in place of the caster's; high all zero: his own.
        float thing_low[4] = {}, thing_high[4] = {};
    };
    // Effects 1, 2 and 7 to 10: the sprinters' aura (72) and the shields on a friend (2, 24).
    struct Boost {
        uint32_t id = 0;
        double until = 0;
        float attack = 1, defense = 1;
        float resist[4] = {};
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
    // A bolt's way.
    struct Flight {
        double aim = 0, speed = 0, life = 0, radius = 50;
    };
    // Where and when a spot on the ground strikes.
    struct Spot {
        double x = 0, y = 0, delay = 0, lasts = 0.05;
    };

    // ---- who and when (creature_casts.cpp) ----
    bool decide_low(Creature& c, CreatureFight& f, double d, int reach);
    bool decide_mage(Creature& c, CreatureFight& f, double d, int reach);
    bool decide_demon(Creature& c, CreatureFight& f, double d, int reach);
    bool decide_special(Creature& c, CreatureFight& f, double d, int reach);
    bool cage(Creature& c, CreatureFight& f, double d, int spell);
    bool band(Creature& c, CreatureFight& f, double d, const Band& keep);
    bool run_about(Creature& c, CreatureFight& f, double radius, int stand);
    bool cast_on_hero(Creature& c, CreatureFight& f, int spell);
    int mage_spell(const Creature& c);
    bool aid(Creature& c, CreatureFight& f);
    bool mage_cast(Creature& c, CreatureFight& f);
    void set_aid(const Creature& c, CreatureFight& f, int spell);
    bool ready(const CreatureFight& f) const { return now_ >= f.cast.ready; }
    void set_deadline(const Creature& c, CreatureFight& f);
    int hostiles(bool casters_only) const;
    bool target_point(const CreatureFight& f, double* x, double* y) const;

    // ---- the specials of single types (creature_specials.cpp) ----
    bool decide_druid(Creature& c, CreatureFight& f, double d, int reach);
    bool decide_black(Creature& c, CreatureFight& f, double d);
    bool decide_trapper(Creature& c, CreatureFight& f);
    bool decide_sharifa(Creature& c, CreatureFight& f);
    bool decide_spider(Creature& c, CreatureFight& f, double d, int reach);
    bool decide_flower(Creature& c, CreatureFight& f, double d, int reach);
    bool blink(Creature& c, CreatureFight& f, int reach);
    void thorns(const Creature& c, const CreatureFight& f, SpellAim at);
    void teleport(Creature& c, double x, double y);
    void release_special(const CreatureCast& cast, const Creature& c, Missile m);
    void release_summon(const CreatureCast& cast, const Creature& c, const Missile& m);
    void release_beast(const CreatureCast& cast, const Creature& c, Missile m);
    void release_art(const CreatureCast& cast, const Creature& c, Missile m);
    void fly(Missile m, const Flight& way);
    bool summoned_alive(uint32_t caster) const;
    void spawn_pending();
    void tend_allies();

    // ---- the weapon arts (creature_arts.cpp) ----
    // The motion of a cast, its speed and the share of it at which it acts.
    struct CastClip {
        int slot = 0;
        MotionTiming motion;
        double rate = 1.0, act = 0.5;
        double length() const { return motion.duration / rate; }
    };
    // A creature in the air on its way to a point.
    struct Leap {
        uint32_t id = 0;
        double x0 = 0, y0 = 0, x1 = 0, y1 = 0, start = 0, until = 0;
        bool harmless = false;  // a player's copy: the host moves it, only the height is ours
    };
    CastClip cast_clip(const Creature& c, const CreatureFight& f, int spell, SpellAim at);
    CastClip art_clip(const Creature& c, const CreatureFight& f, int spell, SpellAim at);
    bool decide_art(Creature& c, CreatureFight& f, double d, int reach);
    bool come_up(Creature& c, CreatureFight& f, double d, int reach);
    int champion_art(double d, int reach);
    int rolled_art(const Creature& c, CreatureFight& f);
    bool decide_mummy(Creature& c, CreatureFight& f, double d, int reach);
    bool decide_mummy_leader(Creature& c, CreatureFight& f, double d, int reach);
    bool throw_dagger(Creature& c, CreatureFight& f);
    bool decide_dryad(Creature& c, CreatureFight& f, double d, int reach);
    bool leap_away(Creature& c, CreatureFight& f);
    bool leap_at_hero(Creature& c, CreatureFight& f);
    bool sees_target(const Creature& c, const CreatureFight& f) const;
    void hand_over(Creature& c, uint32_t weapon);
    void take_bow(Creature& c);
    void blow(const Creature& c, CreatureFight& f);
    void release_weapon_art(const CreatureCast& cast, const Creature& c, Missile m);
    void leap(const CreatureCast& cast, const Creature& c);
    void tick_leaps();
    bool decide_archer(Creature& c, CreatureFight& f, double d, int reach);  // these: creature_archer.cpp
    bool draw_blade(Creature& c, CreatureFight& f, double d, int reach);
    void step_back(Creature& c, CreatureFight& f, bool undead);
    void come_nearer(Creature& c, CreatureFight& f);
    void step_aside(Creature& c, CreatureFight& f);

    // ---- what a spell does (creature_spells.cpp) ----
    void release(const CreatureCast& cast);
    void release_missiles(const CreatureCast& cast, const Creature& c, Missile m);
    void release_spots(const CreatureCast& cast, const Creature& c, Missile m);
    void release_fields(const CreatureCast& cast, const Creature& c, Missile m);
    void add_spot(Missile m, const Spot& spot);
    void release_support(const CreatureCast& cast, Creature& c);
    void shield(const CreatureCast& cast, uint32_t friend_id);
    void apply(const Boost& b, float sign);
    void spell_damage(int spell, int level, float (&damage)[4]) const;
    void strike_foes(Missile& m);
    void raise_dead(const Creature& caster);
    void boost_sprinters(const Creature& caster, int level);
    rules::StrikeResult roll_strike(const Missile& m, const CreatureFight& f, const rules::CombatBlock& defender);
    void missed(const Missile& m, uint32_t hero, uint32_t profile);  // a weapon art's: the clang of the parry
    bool strike(const Missile& m, uint32_t hero);                    // 0 the own hero, else kRemoteHeroBase + player
    void strike_area(Missile& m);
    bool move(Missile& m, double dt);
    void landed(const Missile& m);
    void advance(Missile& m, double dt);
    bool hero_point(uint32_t hero, double* x, double* y, int* floor) const;
    std::vector<uint32_t> heroes() const;
    void draw();

    Combat& c_;
    GameSession& s_;
    CastHook cast_hook_;
    std::vector<Missile> missiles_;
    std::vector<Boost> boosts_;
    std::vector<Leap> leaps_;
    std::vector<Shown> shown_;
    // A summon asked for while the creatures are walked: made on the next tick.
    struct Summoning {
        uint32_t caster = 0;
        int32_t type = 0;
        int level = 1;
        double x = 0, y = 0;
        int floor = 0;
    };
    std::vector<Summoning> pending_;
    std::vector<std::pair<uint32_t, uint32_t>> summoned_;  // (caster, creature)
    double now_ = 0, held_until_ = 0, tend_at_ = 0;
};

}  // namespace sacred::game
