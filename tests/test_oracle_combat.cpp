// S9 (docs/plan.md): the first fight against the original. The values of the hero (health, attack, defence, weapon) and
// the ends of the damage come from measurements in the running original (docs/combat/messung-original.md). The fight as
// a whole is compared through its statistics (docs/module-combat.md "Counted fights"): the dice of the original also
// serve its AI, effects and sound, so no single fight can be repeated blow by blow. The recordings are not in the repo,
// their results stand here.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "game/combat.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "model/mdl.h"
#include "rules/balance.h"
#include "rules/combat.h"
#include "rules/random.h"
#include "scene/actor_models.h"

using namespace sacred;
using namespace sacred::rules;
using sacred::test::check;

namespace {

// Smallest, largest and mean of what was counted.
struct Series {
    int n = 0;
    double sum = 0, low = 1e9, high = -1e9;
    void add(double v) {
        ++n;
        sum += v;
        low = (std::min)(low, v);
        high = (std::max)(high, v);
    }
    double mean() const { return n ? sum / n : 0; }
};

struct FightCount {
    Series hero_hit, foe_hit;        // 1 for a hit, 0 for a miss
    Series hero_damage, foe_damage;  // per hit
    Series blows, seconds, gap, drops;
};

// The first fight as the original was counted (tools/oracle/scenarios/s9-kampf.txt): the Seraphim of a new game on
// level 1 kills goblin warriors 76 at the place of the first ones, with full health and without experience before each.
// The minutes she has survived count, they raise her damage: in the recording from the first to the seventh.
class FirstFight {
public:
    explicit FirstFight(const std::string& dir) : vfs_(dir, ""), pak_(vfs_.require("PAK/models.pak")), models_(pak_) {
        game::SessionConfig cfg;
        cfg.hero.hero_class = 1;
        cfg.seed = 3416;
        s_ = std::make_unique<game::GameSession>(vfs_, cfg);
        s_->load_all();
        models_.set_motion_table(&s_->data().motions);
        s_->combat().set_motion_lookup(scene::fight_motion_lookup(models_, s_->types()));
        s_->game().place_hero(game::CellPos{3300, 2524, 0});
        for (game::Creature& c : s_->population().creatures()) c.gone = true;
        s_->population().compact();
        const game::HeroCharacter& h = s_->character();
        start_.sheet = h.sheet();
        start_.arts = h.arts();
        start_.health = h.max_health();
        start_.inventory = h.inventory();
    }

    // False if the goblin still lives after a minute.
    bool kill_one(FightCount (&levels)[3], double survived) {
        s_->character().restore(start_);
        game::Combat& cb = s_->combat();
        game::CombatSnapshot before = cb.snapshot();
        before.hero = game::HeroFight();  // a new click, not the next strike of the chain on the foe before
        before.hero.survived = survived;
        cb.restore(std::move(before));
        const uint32_t id = goblin();
        Fight f{levels[std::clamp(cb.ensure(id)->level, 1, 2)]};
        cb.attack_until_dead(id);
        for (int frame = 0; frame < 60 * 60 && !f.dead; ++frame) {
            s_->update(1.0 / 60);
            for (const game::CombatEvent& e : cb.take_events()) note(f, e, frame / 60.0);
        }
        if (!f.dead) return false;
        f.count.blows.add(f.blows);
        f.count.seconds.add(f.last - f.first);
        f.count.drops.add(double(cb.take_drops().size()));
        for (game::Creature& c : s_->population().creatures()) c.gone = true;
        s_->population().compact();
        return true;
    }

private:
    struct Fight {
        FightCount& count;
        int blows = 0;
        double first = 0, last = 0;  // time of the hero's blows
        bool dead = false;
    };

    static void note(Fight& f, const game::CombatEvent& e, double at) {
        using Kind = game::CombatEvent::Kind;
        if (e.kind == Kind::Death) f.dead = true;
        const bool hit = e.kind == Kind::Hit && e.amount > 0;
        if (!hit && e.kind != Kind::Parade) return;
        const bool by_hero = e.actor == 0;
        (by_hero ? f.count.hero_hit : f.count.foe_hit).add(hit);
        if (hit) (by_hero ? f.count.hero_damage : f.count.foe_damage).add(e.amount);
        if (!by_hero) return;
        if (f.blows++)
            f.count.gap.add(at - f.last);
        else
            f.first = at;
        f.last = at;
    }

    uint32_t goblin() {
        const game::Hero& h = s_->game().hero();
        game::Creature c;
        c.type = 76;
        c.hostile = c.flags_set = true;
        c.flags = 1;
        c.origin = game::Origin::Script;
        c.x = c.home_x = h.x + 107;  // two cells beside her
        c.y = c.home_y = h.y;
        return s_->population().add_creature(c).id;
    }

    Vfs vfs_;
    ModelPak pak_;
    scene::ActorModels models_;
    std::unique_ptr<game::GameSession> s_;
    game::HeroCharacter::Restore start_;
};

// Three recordings, 323 kills (docs/module-combat.md "Counted fights"). The seconds of a kill are those between blows
// on the same foe, one after the other: here one goblin stands alone, there she changes between four. One number of the
// original: its mean with the 99 % confidence range, for damage also the smallest and largest hit.
struct Counted {
    const char* what;
    Series FightCount::* series;
    double low, mean, high;
    double smallest = 0, largest = 0;
};

constexpr double kRecorded = 433;  // s she was in combat stance at the last blow, 420 and 447 in two recordings

const std::vector<Counted> counted_in_original[2] = {
    // level 1: 163 kills
    {{
        {"hero's share of hits", &FightCount::hero_hit, 0.655, 0.708, 0.756},                 // n = 538
        {"hero's damage per hit", &FightCount::hero_damage, 25.869, 25.982, 26.095, 24, 28},  // n = 381
        {"goblin's share of hits", &FightCount::foe_hit, 0.271, 0.322, 0.378},                // n = 506
        {"goblin's damage per hit", &FightCount::foe_damage, 8.416, 8.748, 9.080, 6, 11},     // n = 163
        {"blows per kill", &FightCount::blows, 3.042, 3.301, 3.559},                          // n = 163
        {"seconds per kill", &FightCount::seconds, 1.776, 1.992, 2.208},                      // n = 163
        {"seconds between two blows", &FightCount::gap, 0.873, 0.880, 0.887},                 // n = 369
        {"drops per kill", &FightCount::drops, 0.194, 0.294, 0.395},                          // n = 163
    }},
    // level 2: 160 kills
    {{
        {"hero's share of hits", &FightCount::hero_hit, 0.590, 0.636, 0.680},                 // n = 755
        {"hero's damage per hit", &FightCount::hero_damage, 25.459, 25.565, 25.670, 24, 27},  // n = 480
        {"goblin's share of hits", &FightCount::foe_hit, 0.283, 0.328, 0.377},                // n = 664
        {"goblin's damage per hit", &FightCount::foe_damage, 8.517, 8.830, 9.144, 6, 12},     // n = 218
        {"blows per kill", &FightCount::blows, 4.410, 4.719, 5.028},                          // n = 160
        {"seconds per kill", &FightCount::seconds, 2.879, 3.143, 3.406},                      // n = 160
        {"seconds between two blows", &FightCount::gap, 0.870, 0.876, 0.882},                 // n = 574
        {"drops per kill", &FightCount::drops, 0.235, 0.331, 0.427},                          // n = 160
    }},
};

void compare_counted(const std::string& game_dir) {
    FirstFight fight(game_dir);
    FightCount levels[3];
    int alive = 0;
    for (int i = 0; i < 1000; ++i) alive += fight.kill_one(levels, kRecorded * i / 1000) ? 0 : 1;
    check(alive == 0, "each of 1000 goblin warriors dies within a minute");
    for (int level = 1; level <= 2; ++level) {
        for (const Counted& c : counted_in_original[level - 1]) {
            const Series& s = levels[level].*c.series;
            char line[200];
            std::snprintf(line, sizeof(line), "level %d, %s: %.3f of %d, original %.3f (%.3f to %.3f)", level, c.what,
                          s.mean(), s.n, c.mean, c.low, c.high);
            check(s.mean() >= c.low && s.mean() <= c.high, line);
            if (c.largest == 0) continue;
            std::snprintf(line, sizeof(line), "level %d, %s: from %.4g to %.4g, original seen %.4g to %.4g", level,
                          c.what, s.low, s.high, c.smallest, c.largest);
            check(s.low <= c.smallest && s.high >= c.largest, line);  // rare ones can be missing in the short count
        }
    }
}

}  // namespace

SACRED_TEST_DATA(combat_first_fight_vs_original) {
    Vfs vfs(game_dir, "");
    const GameData gd = GameData::load(vfs);
    const Balance balance(gd.balance);
    const game::HeroCharacter hero(gd, 1);
    const CombatBlock& hb = hero.block();

    // Gemessen: Leben 119, A 28, D 26, Waffe 30 bis 33 (Engine: A 28,5 und D 26,4 vor dem Abschneiden).
    check(hero.health() == 119 && hero.max_health() == 119, "Heldin Stufe 1: Leben 119");
    check(int(hb.attack) == 28 && int(hb.defense) == 26, "Heldin: A " + std::to_string(int(hb.attack)) + ", D " +
                                                             std::to_string(int(hb.defense)) + " (Original 28, 26)");
    check(std::lround(hb.damage_min[0]) == 30 && std::lround(hb.damage_max[0]) == 33,
          "Heldin: Waffe " + std::to_string(std::lround(hb.damage_min[0])) + " bis " +
              std::to_string(std::lround(hb.damage_max[0])) + " (Original 30 bis 33)");

    const CreatureRecord* rec = gd.creatures.find(76);
    check(rec != nullptr, "Goblinkrieger 76 in Creature.pak");
    if (!rec) return;
    const CombatBlock goblin = compute_creature_block(balance, *rec, 1);

    // Treffer der Heldin an Goblins Stufe 1: gemessen 24 bis 27.
    StrikeContext hero_strikes;
    hero_strikes.attacker_player = true;
    int hit_min = 1 << 30, hit_max = 0, hits = 0;
    Random r(4711);
    for (int i = 0; i < 20000; ++i) {
        const StrikeResult s = resolve_strike(balance, r, hb, goblin, hero_strikes);
        if (!s.hit) continue;
        ++hits;
        hit_min = (std::min)(hit_min, int(s.damage));
        hit_max = (std::max)(hit_max, int(s.damage));
    }
    std::printf("     Heldin gegen Goblin: %d Treffer, Schaden %d bis %d (Original 24 bis 27)\n", hits, hit_min,
                hit_max);
    check(hits > 0 && hit_min >= 24 && hit_max <= 27 && hit_max - hit_min >= 2,
          "Treffer der Heldin an Goblins Stufe 1 liegen in der gemessenen Spanne 24 bis 27");

    // Treffer der Goblins an der Heldin Stufe 1: gemessen 6 bis 11.
    StrikeContext goblin_strikes;
    goblin_strikes.defender_player = true;
    hit_min = 1 << 30, hit_max = 0, hits = 0;
    int below = 0;
    for (int i = 0; i < 20000; ++i) {
        const StrikeResult s = resolve_strike(balance, r, goblin, hb, goblin_strikes);
        if (!s.hit) continue;
        ++hits;
        hit_min = (std::min)(hit_min, int(s.damage));
        hit_max = (std::max)(hit_max, int(s.damage));
        below += s.damage < 7 ? 1 : 0;
    }
    // The first small sample had shown 7 to 11, the counted fights show 6 as well (compare_counted).
    std::printf("     Goblin gegen Heldin: %d Treffer, Schaden %d bis %d, davon unter 7: %d (Original 6 bis 11)\n",
                hits, hit_min, hit_max, below);
    check(hits > 0 && hit_max <= 11, "Treffer der Goblins an der Heldin Stufe 1 überschreiten 11 nicht");

    compare_counted(game_dir);
}
