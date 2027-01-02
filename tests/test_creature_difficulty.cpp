// What Platinum and Niobium give the foes of the heroes (0x579B27 to 0x579C42), and the strikes that go by the types of
// both sides (0x56C134, 0x56C386, 0x56D070).
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

#include "assets/vfs.h"
#include "check.h"
#include "game/actors.h"
#include "game/combat.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "rules/balance.h"
#include "rules/character.h"
#include "rules/combat.h"

using namespace sacred;
using namespace sacred::rules;
using sacred::test::check;

namespace {

constexpr int kGoblin = 76, kLevel = 20;

// Level 20 with the base value of the physical regeneration times 1, 1.5 or 2.
int health_with(const Balance& b, const CreatureRecord& rec, Difficulty d, int base) {
    HealthInput h;
    h.b0 = rec.base[kStrength];
    h.b3 = base;
    h.level = kLevel;
    h.a0 = grown_attribute(h.b0, kLevel);
    h.a3 = grown_attribute(base, kLevel);
    h.hero = false;
    h.difficulty = d;
    return max_health(b, h);
}

CombatBlock fighter(int type) {
    CombatBlock k;
    k.creature_type = type;
    k.level = 10;
    k.attack = k.defense = 50;
    k.damage_min.fill(20);
    k.damage_max.fill(20);
    k.resistance.fill(10);
    return k;
}

StrikeResult blow(const Balance& b, int attacker, int defender, const StrikeContext& ctx) {
    Random r;
    return resolve_strike(b, r, fighter(attacker), fighter(defender), ctx);
}

struct Scene {
    Vfs vfs;
    game::GameSession s;
    Scene(const std::string& dir, Difficulty d) : vfs(dir, ""), s(vfs, config(d)) {
        s.load_all();
        s.game().place_hero(game::CellPos{3237, 2527, 0});
    }
    static game::SessionConfig config(Difficulty d) {
        game::SessionConfig cfg;
        cfg.hero.hero_class = kSeraphim;
        cfg.hero.difficulty = int(d);
        cfg.seed = 9348;
        return cfg;
    }
    uint32_t add(bool hostile) {
        game::Creature c;
        c.type = kGoblin;
        c.hostile = hostile;
        c.flags_set = true;
        c.scripted = true;  // stays where it is
        c.origin = game::Origin::Script;
        c.x = c.home_x = s.game().hero().x + 300;
        c.y = c.home_y = s.game().hero().y;
        return s.population().add_creature(c).id;
    }
};

}  // namespace

SACRED_TEST_DATA(creature_difficulty_health) {
    const Vfs vfs(game_dir, "");
    const GameData g = GameData::load(vfs);
    const Balance b(g.balance);
    const CreatureRecord& rec = *g.creatures.find(kGoblin);
    const int base = rec.base[kPhysRegen];
    const auto shown = [&](Difficulty d) { return compute_creature_block(b, rec, kLevel, d).max_health; };
    check(shown(Difficulty::Gold) == health_with(b, rec, Difficulty::Gold, base), "Gold: the plain base value");
    const int platinum = health_with(b, rec, Difficulty::Platinum, base * 3 / 2);
    const int niobium = health_with(b, rec, Difficulty::Niobium, base * 2);
    check(shown(Difficulty::Platinum) == platinum, "Platinum: base value times 1.5, " + std::to_string(platinum) +
                                                       ", got " + std::to_string(shown(Difficulty::Platinum)));
    check(shown(Difficulty::Niobium) == niobium, "Niobium: base value times 2, " + std::to_string(niobium) + ", got " +
                                                     std::to_string(shown(Difficulty::Niobium)));
}

SACRED_TEST_DATA(creature_difficulty_speeds) {
    const Vfs vfs(game_dir, "");
    const GameData g = GameData::load(vfs);
    const Balance b(g.balance);
    const CreatureRecord& rec = *g.creatures.find(kGoblin);
    ItemValues boots;
    boots.bonus_effect[0] = 811;
    boots.bonus_effect[1] = 812;
    boots.bonus_value[0] = boots.bonus_value[1] = 10;
    CreatureGear gear;
    gear.items = {&boots};
    constexpr bool kBoss = false, kChampion = false;
    const auto block = [&](Difficulty d) { return compute_creature_block(b, rec, 1, d, kBoss, kChampion, gear); };
    const CombatBlock gold = block(Difficulty::Gold), platinum = block(Difficulty::Platinum),
                      niobium = block(Difficulty::Niobium);
    check(gold.attack_speed == 150 && gold.pace == 140, "Gold: 140 and 130 plus the bonuses of the gear");
    check(platinum.attack_speed == 180 && platinum.pace == 170, "Platinum: 170 and 160 plus the same bonuses");
    check(niobium.attack_speed == 210 && niobium.pace == 200, "Niobium: 200 and 190 plus the same bonuses");
}

SACRED_TEST_DATA(creature_difficulty_sides) {
    Scene scene(game_dir, Difficulty::Niobium);
    game::Combat& combat = scene.s.combat();
    const uint32_t foe = scene.add(true), friendly = scene.add(false);
    check(combat.ensure(foe) && combat.ensure(friendly), "Two goblins with values");
    const CombatBlock raised = combat.fight(foe)->block, plain = combat.fight(friendly)->block;
    check(raised.attack_speed == 200 && raised.pace == 190, "A foe has the speeds of Niobium");
    check(plain.attack_speed == 140 && plain.pace == 130, "A peaceful creature keeps its own speeds");

    // SetNPCState computes the values anew (0x462BAC): who joins the hero loses what Niobium gave him.
    for (game::Creature& c : scene.s.population().creatures())
        if (c.id == foe) game::hire(c, game::Follow::Fighter);
    scene.s.update(1.0 / 60.0);
    const game::CreatureFight* hired = combat.fight(foe);
    check(hired && hired->block.attack_speed == 140 && hired->block.pace == 130, "A follower has his own speeds");
    check(hired && hired->block.attributes[kPhysRegen] < raised.attributes[kPhysRegen] &&
              hired->health == hired->block.max_health,
          "and the plain base value, his life stays whole");
}

SACRED_TEST_DATA(creature_strike_big_demon) {
    const Vfs vfs(game_dir, "");
    const GameData g = GameData::load(vfs);
    const Balance b(g.balance);
    StrikeContext ctx;
    ctx.no_roll = true;
    const StrikeResult demon = blow(b, 94, kGoblin, ctx), other = blow(b, 53, kGoblin, ctx);
    for (int k = 0; k < kDamageKinds; ++k)
        check(std::fabs(demon.rolled[k] - other.rolled[k] / 2) < 1e-4, "Type 94 rolls half of every damage");
    check(blow(b, kGoblin, 94, ctx).total == blow(b, kGoblin, 53, ctx).total, "It takes damage like the others");
    ctx.fixed_damage = {40, 30, 20, 10};
    const StrikeResult spell = blow(b, 94, kGoblin, ctx);
    check(std::fabs(spell.rolled[kPhysical] - 20) < 1e-4 && std::fabs(spell.rolled[kPoison] - 5) < 1e-4,
          "Half of the damages of a spell too");
}

SACRED_TEST_DATA(creature_strike_scripted) {
    const Vfs vfs(game_dir, "");
    const GameData g = GameData::load(vfs);
    const Balance b(g.balance);
    StrikeContext ctx;
    ctx.no_roll = true;
    const float usual = blow(b, kGoblin, kGoblin, ctx).total;
    for (const int attacker : {189, 334}) {
        for (const int victim : {188, 245})
            check(std::fabs(blow(b, attacker, victim, ctx).total / usual - 1000) < 0.1,
                  std::to_string(attacker) + " against " + std::to_string(victim) + ": 1,000 times the damage");
        check(blow(b, attacker, kGoblin, ctx).total == usual, "but not against others");
    }
    check(blow(b, 188, 189, ctx).total == usual, "nor the other way round");

    // 0x56C134: a miss of 189 against 188 lands all the same, 334 and 245 have to hit.
    const auto hits = [&](int attacker, int victim) {
        CombatBlock by = fighter(attacker), to = fighter(victim);
        by.attack = 1;
        to.defense = 1e6f;
        Random r;
        int n = 0;
        for (int i = 0; i < 50; ++i) n += resolve_strike(b, r, by, to, StrikeContext{}).hit;
        return n;
    };
    check(hits(189, 188) == 50 && hits(189, 245) < 10 && hits(334, 188) < 10, "Only 189 never misses, and only 188");
}
