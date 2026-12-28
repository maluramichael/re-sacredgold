// The specials of single creature types (docs/combat/creature-spells.md): the ice druid, the black magician, the
// trappers, Sharifa, the spiders, the flowers and the dryad druid's blink (0x4D4E50, 0x4D31C0), what their spit,
// breath and arts then send, and what gets summoned. The rolls follow OpenSacred docs/re/ai.md and arts.md (reported,
// not checked here) where the doc does not say otherwise.
#include <algorithm>
#include <cmath>
#include <iterator>

#include "game/actor_ai.h"
#include "game/actors.h"
#include "game/arts.h"
#include "game/creature_spells.h"
#include "game/game.h"
#include "game/session.h"
#include "game/terrain.h"
#include "gamedata/gamedata.h"
#include "rules/arts.h"
#include "rules/combat.h"

namespace sacred::game {
namespace {

constexpr double kRadians = 3.14159265358979323846 / 180.0;
constexpr int32_t kSharifa = 697, kYoungSpider = 75;

bool down(const CreatureFight& f) {
    return f.phase == CreatureFight::Phase::Dying || f.phase == CreatureFight::Phase::Dead;
}
bool engaged(const CreatureFight& f) {
    return f.phase == CreatureFight::Phase::Engaged || f.phase == CreatureFight::Phase::Strike;
}

}  // namespace

// ---- who and when -------------------------------------------------------------------------------------------------

// Mark 0x209: the cage from afar, a band of 350 to 600; near, in one decision of three a staff art (1018, in one of
// six 1019) or the light blades (17) about itself, then 10 ticks standing.
bool CreatureSpells::decide_druid(Creature& c, CreatureFight& f, double d, int reach) {
    if (cage(c, f, d, 40)) return true;
    if (!c.moving() && band(c, f, d, {350.0, 600.0, 20})) return true;
    double x = 0, y = 0;
    if (!target_point(f, &x, &y)) return false;
    if (d < 5.0 * reach && c_.random().next() % 3 == 0) {
        if (c_.random().next() % 3 == 0)
            start(c, f, c_.random().next() % 6 != 0 ? 1018 : 1019, {x, y});
        else
            start(c, f, 17, {c.x, c.y});
        f.cast.stand = 10;
        return true;
    }
    if (c.moving()) return true;
    return run_about(c, f, 300.0, 3);
}

// Mark 0x20: walks in from beyond 350 (at most 25 orders between casts), from under 200 teleports up to 500 per axis
// away, else casts the ice shards (34) in one decision of two.
bool CreatureSpells::decide_black(Creature& c, CreatureFight& f, double d) {
    double x = 0, y = 0;
    if (!target_point(f, &x, &y)) return false;
    if (d > 350.0 && f.cast.moves < 25) {
        if (c.moving()) return true;
        ++f.cast.moves;
        s_.brain().order_walk(c, x, y, Stride::Walk);
        return true;
    }
    casting::face(c, x, y);
    if (d < 200.0) {
        for (int i = 0; i < 15; ++i) {
            const double px = c.x + double(c_.random().next() % 1001 - 500);
            const double py = c.y + double(c_.random().next() % 1001 - 500);
            if (!c_.sees_cell(c, unit_to_cell(px), unit_to_cell(py))) continue;
            teleport(c, px, py);
            break;
        }
        f.cast.stand = 10;
        return true;
    }
    f.cast.stand = 10;
    return c_.random().next() % 2 == 0 || cast_on_hero(c, f, 34);
}

// Mark 0x1000: in one decision of three, once the deadline passed, the lich (34) throws the venom trap 1052 and 81
// the bomb 1049 at the hero; else they fight.
bool CreatureSpells::decide_trapper(Creature& c, CreatureFight& f) {
    double x = 0, y = 0;
    if (!ready(f) || c_.random().next() % 3 != 1 || !target_point(f, &x, &y)) return false;
    start(c, f, c.type == 34 ? 1052 : 1049, {x, y});
    f.cast.stand = 10;
    return true;
}

// 697 against a foe: heals the hero under a third of his health (0x4D31C0), else 5, 34, 40, 13 or 39.
bool CreatureSpells::decide_sharifa(Creature& c, CreatureFight& f) {
    if (!ready(f)) return false;
    if (!c_.hero_dead() && c_.hero_health() < c_.hero_max_health() / 3) {
        f.cast.aid = kHeroAid;  // ponytail: the own hero only, not a player's
        const Hero& h = s_.game().hero();
        start(c, f, 7, {h.x, h.y});
        return true;
    }
    const uint32_t r = c_.random().next() % 21;
    return cast_on_hero(c, f, r < 5 || r == 20 ? 5 : r < 10 ? 34 : r < 14 ? 40 : r < 17 ? 13 : 39);
}

// The spiders: from 371 on in 5 of 101 decisions their shot (75) or spit. Near, the medium one shoots (alone always,
// else one of three); the giant one (55) brings young in one of three, and it and the crab queen (348) spit from
// reach to reach + 400 in two of three, at a ranged hero always.
bool CreatureSpells::decide_spider(Creature& c, CreatureFight& f, double d, int reach) {
    const uint32_t r = c_.random().next();
    if (d >= 371.0) return r % 101 < 5 && cast_on_hero(c, f, c.type == kYoungSpider ? kShot : kSpit);
    if (c.type == kYoungSpider) return (hostiles(false) <= 1 || r % 3 == 0) && cast_on_hero(c, f, kShot);
    if (r % 3 == 2) {
        // ponytail: one brood at a time, the original was not seen to count them.
        if (c.type == 55) return !summoned_alive(c.id) && cast_on_hero(c, f, kYoung);
        return cast_on_hero(c, f, kSpit);
    }
    return d > reach && d < reach + 400.0 && (c_.hero_ranged() || r / 3 % 3 != 0) && cast_on_hero(c, f, kSpit);
}

// Mark 0x211 (0x4D9674): the flowers 186 and 333 never walk; hand to hand when near, in one decision of seven a spit
// from under 400 and the leap (1043) at the hero from 400 to 800.
bool CreatureSpells::decide_flower(Creature& c, CreatureFight& f, double d, int reach) {
    if (d <= reach + 15.0) return false;
    double x = 0, y = 0;
    if (!target_point(f, &x, &y)) return false;
    if (d >= 1.5 * reach && d < 800.0 && c_.random().next() % 7 == 1) {
        if (d < 400.0) return cast_on_hero(c, f, kSpit);
        if (leap_at_hero(c, f)) return true;
    }
    casting::halt(c);
    casting::face(c, x, y);
    return true;
}

// The dryad druid (216), in one decision of six, at a hero who fights it: to three reaches beside him, thorns at him,
// the next cast in 2 s.
bool CreatureSpells::blink(Creature& c, CreatureFight& f, int reach) {
    double x = 0, y = 0;
    if (c_.random().next() % 6 != 0 || (!f.target && c_.hero().target != c.id) || !target_point(f, &x, &y) ||
        !c_.sees_cell(c, unit_to_cell(x), unit_to_cell(y)))
        return false;
    const double a = double(c_.random().next() % 361) * kRadians;
    const double px = x + std::cos(a) * 3.0 * reach, py = y + std::sin(a) * 3.0 * reach;
    if (!s_.terrain().walkable(unit_to_cell(px), unit_to_cell(py), c.floor)) return false;
    teleport(c, px, py);
    casting::face(c, x, y);
    thorns(c, f, {x, y});
    f.cast.ready = now_ + 2.0;
    return true;
}

// 0x4D2E10: the poison cloud (39) at the point at level floor(L / 5) + 1 and five more at floor(L / 7) + 1 on a ring
// of 100.
void CreatureSpells::thorns(const Creature& c, const CreatureFight& f, SpellAim at) {
    const rules::SpellRecord* s = rules::known_spell(39);
    if (!s) return;
    for (int i = 0; i < 6; ++i) {
        const int level = f.level / (i == 0 ? 5 : 7) + 1;
        Missile m;
        m.caster = c.id;
        m.spell = 39;
        m.level = f.level;
        m.floor = c.floor;
        m.rehit = 1.0;
        spell_damage(39, level, m.damage);
        const double ring = i == 0 ? 0.0 : 100.0, a = 72.0 * (i - 1) * kRadians;
        const double x = at.x + std::cos(a) * ring, y = at.y + std::sin(a) * ring;
        for (int k = casting::count(*s, 2, level, 20); k > 0; --k) {
            const double px = x + double(c_.random().next() % 101), py = y + double(c_.random().next() % 101);
            add_spot(m, {px, py, 0.0, double(rules::spell_value(*s, 1, level))});
        }
    }
    if (cast_hook_) cast_hook_({c.id, 39, f.level / 5 + 1, at.x, at.y, c.floor});  // the players see one cloud
}

void CreatureSpells::teleport(Creature& c, double x, double y) {
    casting::halt(c);
    c_.arts_->burst(c.x, c.y, c.floor, 0xff80ff80u, 60, 0.6);
    c.x = x;
    c.y = y;
    c_.arts_->burst(c.x, c.y, c.floor, 0xff80ff80u, 60, 0.6);
}

// ---- what they send -----------------------------------------------------------------------------------------------

void CreatureSpells::release_special(const CreatureCast& cast, const Creature& c, Missile m) {
    std::fill(std::begin(m.damage), std::end(m.damage), 0.0f);
    if (creature_art(cast.spell))
        release_weapon_art(cast, c, m);
    else if (cast.spell == 3 || cast.spell == kYoung)
        release_summon(cast, c, m);
    else if (cast.spell == kShot || cast.spell == kSpit || cast.spell == kBreath)
        release_beast(cast, c, m);
    else
        release_art(cast, c, m);
}

void CreatureSpells::fly(Missile m, const Flight& way) {
    m.dx = std::cos(way.aim), m.dy = std::sin(way.aim);
    m.speed = way.speed;
    m.until = m.start + way.life;
    m.radius = way.radius;
    missiles_.push_back(m);
}

// Spell 3: the bear and its like on the caster's distance about the target, the first free degree from a random one.
// The young: 2 (3/9), 3 (4/9) or 4 (2/9) of level L / 2 + 1 about the caster.
void CreatureSpells::release_summon(const CreatureCast& cast, const Creature& c, const Missile& m) {
    if (cast.harmless) return;
    if (cast.spell == kYoung) {
        const uint32_t r = c_.random().next() % 9;
        for (int i = 0, n = r < 3 ? 2 : r < 7 ? 3 : 4; i < n; ++i) {
            const double a = 360.0 * kRadians * i / n;
            pending_.push_back(
                {c.id, kYoungSpider, m.level / 2 + 1, c.x + std::cos(a) * 60.0, c.y + std::sin(a) * 60.0, m.floor});
        }
        return;
    }
    const int32_t type = summoned_type(c.type, c_.random().next() % 2 != 0);
    const double span = casting::dist(cast.x, cast.y, c.x, c.y);
    const uint32_t turn = c_.random().next() % 361 + 1;
    for (uint32_t k = 0; k < 360; ++k) {
        const double a = double(turn + k) * kRadians;
        const double x = cast.x + std::cos(a) * span, y = cast.y + std::sin(a) * span;
        if (!s_.terrain().walkable(unit_to_cell(x), unit_to_cell(y), m.floor)) continue;
        pending_.push_back({c.id, type, m.level, x, y, m.floor});
        return;
    }
}

// The spider's shot and spit, the dragon's breath.
void CreatureSpells::release_beast(const CreatureCast& cast, const Creature& c, Missile m) {
    const CreatureFight* f = c_.fight(c.id);
    if (!f) return;
    const double aim = std::atan2(cast.y - c.y, cast.x - c.x);
    if (cast.spell == kShot) {  // no damages: the spider's own strike
        fly(m, {aim, 400.0, 2.0, 40.0});
        return;
    }
    if (cast.spell == kBreath) {  // ground fires ahead, one every 0.3 s from 1.5 s to 4 s
        m.damage[rules::kPhysical] = float(std::floor(2.0 * (m.level + 9)));
        m.damage[rules::kFire] = float(std::floor(2.5 * (m.level + 9)));
        m.radius = 90.0;
        m.rehit = 10.0;  // each fire strikes once
        for (int i = 0; i < 9; ++i) {
            const double r = 150.0 + 25.0 * i;
            add_spot(m, {c.x + std::cos(aim) * r, c.y + std::sin(aim) * r, 1.5 + 0.3 * i, 0.3});
        }
        return;
    }
    // spiderpuke_dmg (ph 1, po 5) L (1 + dex / 200); it flies 455 to 606.
    // ponytail: without the skill 2 curve.
    const double share = c.type == 186 ? 0.8 : c.type == 333 ? 0.5 : 1.0;
    const double base = share * m.level * (1.0 + f->block.attributes[rules::kDexterity] / 200.0);
    m.damage[rules::kPhysical] = float(std::floor(base));
    m.damage[rules::kPoison] = float(std::floor(5.0 * base));
    m.rehit = 1.0;
    if (c.type == 348 && c_.random().next() % 2 != 0) {  // the crab queen's cage beside it
        Missile cage_at = m;
        cage_at.spell = 40;
        cage_at.radius = 10.0;
        add_spot(cage_at, {cast.x, cast.y});
    }
    fly(m, {aim, 550.0, 0.83 + double(c_.random().next() % 29) / 100.0, 40.0});
}

// The weapon arts 1018, 1019 (ice druid), 1049 and 1052 (trappers).
void CreatureSpells::release_art(const CreatureCast& cast, const Creature& c, Missile m) {
    const CreatureFight* f = c_.fight(c.id);
    if (!f) return;
    const int level = cast.level;
    if (cast.spell == 1049 || cast.spell == 1052) {
        // The bomb: once 6 + 9 L physical and 12 + 18 L fire. The venom trap: 4 + 5 L physical and poison a second
        // for min(24 + L, 50) s. Both radius 80, after 2/3 s of flight.
        const bool bomb = cast.spell == 1049;
        const float all = rules::level_band_factor(c_.balance(), 5 * level - 2, true);
        m.damage[rules::kPhysical] = std::floor(float(bomb ? 6 + 9 * level : 4 + 5 * level) * all);
        m.damage[bomb ? rules::kFire : rules::kPoison] =
            std::floor(float(bomb ? 12 + 18 * level : 4 + 5 * level) * all);
        m.radius = 80.0;
        m.rehit = bomb ? 0.0 : 1.0;
        add_spot(m, {cast.x, cast.y, 2.0 / 3.0, bomb ? 0.05 : double((std::min)(24 + level, 50))});
        return;
    }
    // 1018: the staff's ball, record 8 times the weapon factors, flies on. 1019: two bolts, record 51 times the
    // spell factors.
    // ponytail: one shot per art; the original keeps the staff's bolts for 29.5 + 0.5 L s.
    const bool two = cast.spell == 1019;
    const rules::SpellRecord* r = rules::known_spell(two ? 51 : 8);
    if (!r) return;
    for (int k = 0; k < 4; ++k)
        m.damage[k] = std::floor(float(rules::spell_pair(*r, k, level)) *
                                 (two ? f->block.spell_factor : f->block.damage_factor)[size_t(k)]);
    m.rehit = 1.0;
    const double aim = std::atan2(cast.y - c.y, cast.x - c.x);
    fly(m, {aim, two ? 400.0 : 200.0, two ? 2.0 : 3.0});
    if (two) {
        m.start += 0.1;
        fly(m, {aim, 400.0, 2.0});
    }
}

// A missile of an ally strikes the hostile creatures it covers, for the hero.
void CreatureSpells::strike_foes(Missile& m) {
    std::vector<uint32_t> hit;
    for (const auto& [id, f] : c_.fights_) {
        if (!f.hostile || !f.attackable || down(f)) continue;
        const Creature* t = c_.creature(id);
        if (t && !t->gone && t->floor == m.floor && casting::dist(t->x, t->y, m.x, m.y) <= m.radius + f.size / 2.0)
            hit.push_back(id);
    }
    // ponytail: her cage (40) does not hold a creature.
    for (const uint32_t id : hit) c_.arts_->sure_strike(id, m.damage);
    if (hit.empty()) return;
    if (m.rehit > 0)
        m.next = now_ + m.rehit;
    else
        m.until = now_;
}

bool CreatureSpells::summoned_alive(uint32_t caster) const {
    for (const Summoning& s : pending_)
        if (s.caster == caster) return true;
    for (const auto& [by, id] : summoned_) {
        const Creature* c = by == caster ? c_.creature(id) : nullptr;
        const CreatureFight* f = c ? c_.fight(id) : nullptr;
        if (c && !c->gone && !c->dead && (!f || !down(*f))) return true;
    }
    return false;
}

// Summoned creatures are hostile, on the caster's level, without a master.
void CreatureSpells::spawn_pending() {
    summoned_.erase(std::remove_if(summoned_.begin(), summoned_.end(),
                                   [&](const auto& s) { return c_.creature(s.second) == nullptr; }),
                    summoned_.end());
    for (const Summoning& s : pending_) {
        const CreatureRecord* rec = s_.data().creatures.find(uint32_t(s.type));
        if (!rec || !s_.terrain().walkable(unit_to_cell(s.x), unit_to_cell(s.y), s.floor)) continue;
        Creature c;
        c.type = s.type;
        c.origin = Origin::Script;
        c.floor = c.home_floor = s.floor;
        c.x = c.home_x = s.x;
        c.y = c.home_y = s.y;
        c.hostile = true;
        c.flags_set = true;
        c.awake = true;
        c.level = std::clamp(s.level, 1, 250);
        const int level = c.level;
        const uint32_t id = s_.population().add_creature(std::move(c)).id;
        CreatureFight* f = c_.ensure(id);
        const Creature* made = c_.creature(id);
        if (!f || !made) continue;
        f->level = level;
        c_.make_creature_block(*made, *rec, *f);
        f->health = (std::max)(1, f->block.max_health);
        summoned_.emplace_back(s.caster, id);
        c_.arts_->burst(s.x, s.y, s.floor, 0xff80ff80u, 80, 0.8);
    }
    pending_.clear();
}

// Sharifa casts at a creature that fights within 700 of the hero. She never gets an engaged fight of her own: her
// cast ends idle (combat.cpp), so she goes on following him.
void CreatureSpells::tend_allies() {
    if (c_.hero_dead()) return;
    const Hero& h = s_.game().hero();
    uint32_t foe = 0;
    double best = 700.0;
    for (const auto& [id, f] : c_.fights_) {
        const Creature* t = f.hostile && engaged(f) ? c_.creature(id) : nullptr;
        const double d = t && t->floor == h.floor ? casting::dist(h.x, h.y, t->x, t->y) : best;
        if (d < best) best = d, foe = id;
    }
    if (!foe) return;
    for (Creature& c : s_.population().creatures()) {
        if (c.type != kSharifa || c.gone || c.dead || c.remote || c.hostile || c.floor != h.floor ||
            casting::dist(h.x, h.y, c.x, c.y) > 700.0)
            continue;
        CreatureFight* f = c_.ensure(c.id);
        if (!f || f->phase != CreatureFight::Phase::Idle) continue;
        f->target = foe;
        if (!decide_sharifa(c, *f)) f->target = 0;
    }
}

}  // namespace sacred::game
