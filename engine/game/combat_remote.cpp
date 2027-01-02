// Mehrspieler: die Teile des Kampfs, bei denen Held und Kreatur auf verschiedenen Rechnern leben
// (coop/net_world.h, docs/module-net.md "Gemeinsame Kreaturen", "Kreaturen greifen Spieler an").
#include <algorithm>
#include <cmath>

#include "game/actors.h"
#include "game/arts.h"
#include "game/combat.h"
#include "game/creature_spells.h"
#include "game/game.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "game/terrain.h"
#include "gamedata/gamedata.h"
#include "rules/party.h"

namespace sacred::game {
namespace {
// Wie in combat.cpp (docs/re/ai.md "Dormant and awake"): wecken bis 800, laufend bis 400, wach bis 1.500 x 1.000.
constexpr double kWake = 800.0, kWakeMoving = 400.0;
constexpr double kAwakeX = 1500.0, kAwakeY = 1000.0;
constexpr double kHitReachCreature = 3.0;
// Erfahrung teilt sich unter denen, die so nah am Gefallenen stehen (eigene Festlegung).
constexpr double kShareRange = 2000.0;
// Wer schon einen Gegner hat, wechselt erst, wenn ein anderer Held so viel näher ist (eigene Festlegung).
constexpr double kSwitchGap = 150.0;

double dist(double ax, double ay, double bx, double by) {
    return std::hypot(ax - bx, ay - by);
}
bool is_down(const CreatureFight& f) {
    return f.phase == CreatureFight::Phase::Dying || f.phase == CreatureFight::Phase::Dead;
}
}  // namespace

bool Combat::remote_strike(uint32_t id, const rules::CombatBlock& attacker, rules::StrikeContext ctx, uint8_t player) {
    CreatureFight* f = ensure(id);
    Creature* c = creature(id);
    if (!f || !c || !f->attackable || f->phase == CreatureFight::Phase::Dying || f->phase == CreatureFight::Phase::Dead)
        return false;
    ctx.difficulty = difficulty_;
    ctx.attacker_player = true;
    ctx.defender_player = false;
    const rules::StrikeResult res = rules::resolve_strike(balance_, random_, attacker, f->block, ctx);
    f->ring = time_ + 7.0;
    // Wer eine Kreatur angreift, wendet sich ihm zu (wie beim eigenen Helden in hero_land_hit).
    const RemoteHero* who = player ? remote_hero(player) : nullptr;
    if (who && who->has_block && !who->dead && f->hostile) {
        f->target = kRemoteHeroBase + player;
        if (f->phase == CreatureFight::Phase::Idle) {
            f->phase = CreatureFight::Phase::Engaged;
            f->phase_time = 0;
            c->fighting = true;
            c->scripted = false;
            c->goto_pending = false;
            ++stats_.engagements;
        }
    }
    alarm_group(*c, f->target, 3);
    if (!res.hit) {
        emit(CombatEvent::Kind::Parade, 0, id, 0, c->x, c->y, c->floor);
        return true;
    }
    f->health -= res.damage;
    emit(CombatEvent::Kind::Hit, 0, id, res.damage, c->x, c->y, c->floor);
    if (f->health <= 0) {
        killer_player_ = player;
        kill(*c, *f, Slayer::Hero);  // Beute, Erfahrung des Hosts, Todesfunktionen wie bei einem eigenen Schlag
        killer_player_ = 0;
    } else if (f->phase != CreatureFight::Phase::Strike) {
        f->hit_clip = 0;
    }
    return true;
}

void Combat::remote_result(uint32_t id, int damage, bool died) {
    const Creature* c = creature(id);
    const CreatureFight* f = fight(id);
    if (!c || !f) return;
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
    // Die Erfahrung teilt der Host (share_experience) und schickt sie als eigene Nachricht.
    if (died) emit(CombatEvent::Kind::Death, 0, id, 0, c->x, c->y, c->floor, f->voice, f->voice ? 7 : -1);
}

// ---- Helden der Spieler beim Host -------------------------------------------------------------------------------

void Combat::set_remote_hero(const RemoteHero& h, bool with_block) {
    for (RemoteHero& r : remote_) {
        if (r.player != h.player) continue;
        const bool had = r.has_block;
        rules::CombatBlock keep = std::move(r.block);
        r = h;
        if (!with_block) {
            r.block = std::move(keep);
            r.has_block = had;
        }
        return;
    }
    remote_.push_back(h);
}

void Combat::remove_remote_hero(uint8_t player) {
    const uint32_t id = kRemoteHeroBase + player;
    for (auto& kv : fights_) {
        if (kv.second.target != id) continue;
        if (Creature* c = creature(kv.first)) stand_down(*c, kv.second);
    }
    remote_.erase(
        std::remove_if(remote_.begin(), remote_.end(), [&](const RemoteHero& r) { return r.player == player; }),
        remote_.end());
}

const Combat::RemoteHero* Combat::remote_hero(uint8_t player) const {
    for (const RemoteHero& r : remote_)
        if (r.player == player) return &r;
    return nullptr;
}

Combat::RemoteHero* Combat::remote_mut(uint32_t target) {
    if (!is_remote_hero_id(target)) return nullptr;
    for (RemoteHero& r : remote_)
        if (kRemoteHeroBase + r.player == target) return &r;
    return nullptr;
}

bool Combat::remote_target_point(uint32_t target, double* x, double* y) const {
    if (!is_remote_hero_id(target)) return false;
    const RemoteHero* r = remote_hero(uint8_t(target - kRemoteHeroBase));
    if (!r) return false;
    *x = r->x;
    *y = r->y;
    return true;
}

uint32_t Combat::pick_player_target(const Creature& c, const CreatureFight& f) const {
    const Hero& h = s_.game().hero();
    uint32_t best = 0;
    double best_d = 1e18;
    const auto consider = [&](uint32_t id, double x, double y) {
        const double d = dist(c.x, c.y, x, y);
        if (d < best_d) {
            best_d = d;
            best = id;
        }
    };
    if (!hero_dead() && h.floor == c.floor) consider(0, h.x, h.y);
    for (const RemoteHero& r : remote_)
        if (!r.dead && r.has_block && r.floor == c.floor) consider(kRemoteHeroBase + r.player, r.x, r.y);
    if (best_d > 1e17) return f.target;  // keiner auf dieser Ebene: der alte Gegner (die Prüfung gibt ihn auf)
    // Der alte Gegner bleibt, solange kein anderer deutlich näher ist.
    double cur_d = 1e18;
    bool cur_ok = false;
    if (f.target == 0) {
        cur_ok = !hero_dead() && h.floor == c.floor;
        cur_d = dist(c.x, c.y, h.x, h.y);
    } else if (const RemoteHero* r = remote_hero(uint8_t(f.target - kRemoteHeroBase))) {
        cur_ok = !r->dead && r->has_block && r->floor == c.floor;
        cur_d = dist(c.x, c.y, r->x, r->y);
    }
    if (cur_ok && cur_d <= best_d + kSwitchGap) return f.target;
    return best;
}

CreatureFight* Combat::wake_for_remote(Creature& c, CreatureFight* f) {
    if (!c.hostile || c.scripted || c.goto_pending || arts_->holds(c.id) || arts_->converted(c.id)) return f;
    if (!s_.store().loaded(c.sector_x(), c.sector_y()) || !s_.data().creatures.find(uint32_t(c.type))) return f;
    const RemoteHero* best = nullptr;
    double best_d = 1e18;
    for (const RemoteHero& r : remote_) {
        if (r.dead || !r.has_block || r.floor != c.floor) continue;
        if (std::fabs(c.x - r.x) > kAwakeX || std::fabs(c.y - r.y) > kAwakeY) continue;
        const double d = dist(c.x, c.y, r.x, r.y);
        if (d <= (r.moving ? kWakeMoving : kWake) && d < best_d) {
            best_d = d;
            best = &r;
        }
    }
    if (!best) return f;
    if (!f) f = ensure(c.id);
    if (!f) return f;
    const rules::DifficultyRules dr = rules::difficulty_rules(balance_, difficulty_);
    const int bronze = rules::bronze_level(f->level, dr.off_level_proz, dr.base_off_level);
    if ((f->block.champion || f->block.boss || rules::creature_engages(balance_, bronze, best->block.level)) &&
        sees_cell(c, unit_to_cell(best->x), unit_to_cell(best->y))) {
        f->phase = CreatureFight::Phase::Engaged;
        f->phase_time = 0;
        f->target = kRemoteHeroBase + best->player;
        f->fled = false;
        c.fighting = true;
        ++stats_.engagements;
    }
    return f;
}

int Combat::reach_to_remote(const Creature& c, const RemoteHero& hero) const {
    return (type_size(c.type, creature_weapon(c) != 0) + type_size(int32_t(hero.hero_class), true)) / 2;
}

void Combat::strike_remote_hero(Creature& c, CreatureFight& f) {
    RemoteHero* rh = remote_mut(f.target);
    if (!rh || rh->dead || !rh->has_block) return;
    if (dist(c.x, c.y, rh->x, rh->y) > kHitReachCreature * reach_to_remote(c, *rh)) return;
    emit(CombatEvent::Kind::Woosh, c.id, 0, 0, rh->x, rh->y, rh->floor,
         uint32_t(weapon_woosh_profile(creature_weapon_class(c))), 5);
    rules::StrikeContext ctx;
    ctx.difficulty = difficulty_;
    ctx.defender_player = true;
    ctx.attacker_weapon = creature_weapon(c) != 0;
    const rules::StrikeResult res = rules::resolve_strike(balance_, random_, f.block, rh->block, ctx);
    if (!res.hit) return;
    ++stats_.creature_hits;
    stats_.damage_taken += res.damage;
    rh->health = (std::max)(1, rh->health - res.damage);  // Schätzung; das Leben führt der Spieler (Vitals)
    if (hero_hit_hook_) {
        HeroHit hit;
        hit.attacker = c.id;
        hit.damage = res.damage;
        hit.attacker_level = f.level;
        hit.weapon_class = creature_weapon_class(c);
        hit.profile = creature_weapon_profile(c);
        hero_hit_hook_(rh->player, hit);
    }
}

void Combat::apply_remote_hit(const HeroHit& hit) {
    if (hero_dead() || hit.damage < 0) return;
    // Die Abwehr des Spielers wirkt bei ihm (eigene Festlegung): ein Sprung lässt Schläge vorbei, der Lichtschild lenkt
    // Pfeile ab (wie in creature_land_hit).
    if (arts_->spares_hero()) return;
    if ((hit.weapon_class == 7 || hit.weapon_class == 12 || hit.weapon_class == 13) &&
        arts_->turns_arrow(hit.attacker_level))
        return;
    if (hit.spell &&
        (spells_->defends(hit.attacker, hit.attacker_level) || arts_->turns_spell(hit.attacker_level, hit.damage)))
        return;
    hero_.fight_until = (std::max)(hero_.fight_until, time_ + 2.0);
    if (hit.knock > 0) {
        const float stonewall = hero_block().effects.stonewall;
        if (stonewall > 0 && random_.below(100) < rules::item_chance(balance_, 861, stonewall)) return;
        spells_->knock_hero(hit.attacker, hit.knock);
    }
    if (hit.hold > 0) spells_->hold_hero(hit.hold);
    if (hit.damage > 0) hero_takes_damage(hit.attacker, hit.attacker_level, hit.damage, hit.profile);
}

void Combat::apply_remote_experience(uint32_t xp, uint32_t creature_id) {
    const Hero& h = s_.game().hero();
    emit(CombatEvent::Kind::Experience, 0, creature_id, int(xp), h.x, h.y, h.floor);
    add_experience(xp);
}

// Erfahrung einer Tötung (OpenSacred docs/re/fight.md, 0x57D860): in einer Gruppe wächst der Topf mit
// Teambonus^min(n - 1, 3) und teilt sich nach (L + 9)^2 (rules/party.h). Mitglieder sind der Schläger und alle
// lebenden Helden nahe der Leiche (eigene Festlegung: jeder Spieler der Sitzung gehört zur Gruppe).
void Combat::share_experience(const Creature& c, uint32_t pool, uint8_t killer) {
    const Hero& h = s_.game().hero();
    struct Member {
        int player;  // -1 der eigene Held
        int level;
    };
    std::vector<Member> members;
    if (killer == 0 || (!hero_dead() && dist(c.x, c.y, h.x, h.y) <= kShareRange)) members.push_back({-1, hero_level()});
    for (const RemoteHero& r : remote_) {
        if (!r.has_block) continue;
        if (r.player == killer || (!r.dead && dist(c.x, c.y, r.x, r.y) <= kShareRange))
            members.push_back({int(r.player), r.block.level});
    }
    if (members.empty()) return;
    std::vector<int> levels;
    levels.reserve(members.size());
    for (const Member& m : members) levels.push_back(m.level);
    const std::vector<uint32_t> shares =
        rules::party_shares(rules::party_pool(balance_, pool, int(members.size())), levels);
    for (size_t i = 0; i < members.size(); ++i) {
        if (members[i].player < 0) {
            emit(CombatEvent::Kind::Experience, 0, c.id, int(shares[i]), h.x, h.y, h.floor);
            add_experience(shares[i]);
        } else if (experience_hook_) {
            experience_hook_(uint8_t(members[i].player), shares[i], c.id);
        }
    }
}

// ---- Wirkungen der Kampfkünste auf Kreaturen des Hosts ------------------------------------------------------------

bool Combat::report_art_effect(uint32_t creature_id, const ArtEffect& e) {
    const Creature* c = creature(creature_id);
    if (!c || !c->remote || !art_effect_hook_) return false;
    art_effect_hook_(creature_id, e);
    return true;
}

bool Combat::apply_art_effect(uint8_t player, uint32_t creature_id, const ArtEffect& e) {
    CreatureFight* f = ensure(creature_id);
    Creature* c = creature(creature_id);
    if (!f || !c || c->remote || !f->attackable || is_down(*f)) return false;
    if (e.kind != ArtEffect::Kind::Knock && (f->block.boss || f->block.champion)) return false;
    arts_->apply_remote_effect(creature_id, int(e.kind), e.amount, e.dx, e.dy);
    if (e.kind == ArtEffect::Kind::Knock && f->hostile && remote_hero(player)) {
        f->target = kRemoteHeroBase + player;
        if (f->phase == CreatureFight::Phase::Idle) {
            f->phase = CreatureFight::Phase::Engaged;
            f->phase_time = 0;
            c->fighting = true;
        }
    }
    return true;
}

}  // namespace sacred::game
