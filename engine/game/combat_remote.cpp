// Mehrspieler: die Teile des Kampfs, bei denen Held und Kreatur auf verschiedenen Rechnern leben
// (coop/net_world.h, docs/module-net.md "Gemeinsame Kreaturen").
#include "game/combat.h"

#include <cmath>

#include "game/actors.h"
#include "game/game.h"
#include "game/session.h"
#include "game/terrain.h"
#include "gamedata/gamedata.h"

namespace sacred::game {
namespace {
constexpr double kShareRange = 2000.0;  // Erfahrung, wenn der Held so nah am Gefallenen steht (eigene Festlegung)
}

bool Combat::remote_strike(uint32_t id, const rules::CombatBlock& attacker, rules::StrikeContext ctx) {
    CreatureFight* f = ensure(id);
    Creature* c = creature(id);
    if (!f || !c || !f->attackable || f->phase == CreatureFight::Phase::Dying || f->phase == CreatureFight::Phase::Dead)
        return false;
    ctx.difficulty = difficulty_;
    ctx.attacker_player = true;
    ctx.defender_player = false;
    const rules::StrikeResult res = rules::resolve_strike(balance_, random_, attacker, f->block, ctx);
    f->ring = time_ + 7.0;
    if (!res.hit) {
        emit(CombatEvent::Kind::Parade, 0, id, 0, c->x, c->y, c->floor);
        return true;
    }
    f->health -= res.damage;
    emit(CombatEvent::Kind::Hit, 0, id, res.damage, c->x, c->y, c->floor);
    if (f->health <= 0)
        kill(*c, *f, true);  // Beute, Erfahrung des Hosts, Todesfunktionen wie bei einem eigenen Schlag
    else if (f->phase != CreatureFight::Phase::Strike)
        f->hit_clip = 0;
    return true;
}

void Combat::remote_result(uint32_t id, int damage, bool died) {
    const Creature* c = creature(id);
    const CreatureFight* f = fight(id);
    if (!c || !f) return;
    const Hero& h = s_.game().hero();
    if (damage > 0) {
        DamageNumber n;
        n.x = c->x;
        n.y = c->y;
        n.height = s_.terrain().stand_height(c->x, c->y, c->floor);
        n.floor = c->floor;
        n.value = damage;
        numbers_.push_back(n);
        emit(CombatEvent::Kind::Hit, 0, id, damage, c->x, c->y, c->floor, hero_.weapon_profile, 1);
    }
    if (!died) return;
    emit(CombatEvent::Kind::Death, 0, id, 0, c->x, c->y, c->floor, f->voice, f->voice ? 7 : -1);
    const CreatureRecord* rec = s_.data().creatures.find(uint32_t(c->type));
    if (!rec || hero_dead() || std::hypot(c->x - h.x, c->y - h.y) > kShareRange) return;
    const rules::DifficultyRules dr = rules::difficulty_rules(balance_, difficulty_);
    rules::KillContext k;
    k.creature_level_bronze = rules::bronze_level(f->level, dr.off_level_proz, dr.base_off_level);
    k.hero_level = hero_level();
    k.exp_a = rec->exp_a;
    k.exp_b = rec->exp_b;
    k.difficulty = difficulty_;
    k.boss = f->block.boss;
    k.champion = f->block.champion;
    const uint32_t xp = rules::kill_experience(balance_, k);
    emit(CombatEvent::Kind::Experience, 0, id, int(xp), h.x, h.y, h.floor);
    add_experience(xp);
}

}  // namespace sacred::game
