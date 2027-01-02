// What a creature's spell does once it acts (docs/combat/creature-spells.md): bolts, homing fires and spots on the
// ground that strike the heroes, the holds, the raising (43), the heal (7) and the sprinters' aura (72). The executor
// is 0x522480; the objects' speeds, sizes and times follow OpenSacred docs/re/arts.md "The creatures' own spells" and
// "The spells' executor" (not checked here). Every strike goes through the hero's resistances without a hit roll; a
// spell without damages in its record (49, 50) is the caster's own strike with its hit chance.
#include "game/creature_spells.h"

#include <algorithm>
#include <cmath>

#include "game/actors.h"
#include "game/arts.h"
#include "game/game.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "game/terrain.h"
#include "gamedata/gamedata.h"
#include "rules/arts.h"
#include "rules/combat.h"

namespace sacred::game {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kBody = 40.0;  // ponytail: one size for every hero, the type's size if a near miss matters

using casting::dist;
bool down(const CreatureFight& f) {
    return f.phase == CreatureFight::Phase::Dying || f.phase == CreatureFight::Phase::Dead;
}
// Which spells the target may turn aside (0x561860; the objects of 50, 52, 69, 70 and 71 do not ask).
bool turnable(int spell) {
    return spell < kSpit && spell != 50 && spell != 52 && spell != 69 && spell != 70 && spell != 71;
}
// The kind the demon prince's fan deals, by its type (0x5B25BC): physical, fire, magic, poison.
int fan_kind(int32_t type) {
    return type == 185 ? 3 : type == 250 ? 1 : type == 251 ? 2 : 0;
}
uint32_t spell_color(int spell) {
    switch (spell) {
        case 13:
        case 33:
        case 49:
            return 0xffbfd8ffu;
        case 15:
            return 0xfffff2a0u;
        case 25:
            return 0xff909090u;
        case 34:
            return 0xffa0e0ffu;
        case 29:
            return 0xffb0c8a0u;
        case 38:
        case 39:
        case 40:
        case kSpit:
        case 1052:
            return 0xff40a040u;
        case kShot:
        case 53:
            return 0xffffffffu;
        case 1008:
        case 1062:
        case kBowShot:
            return 0xffd0c090u;
        case 1004:
            return 0xffff8030u;
        case 1013:
            return 0xffc8d0d8u;
        default:
            return 0xffff7a1au;  // the fires
    }
}
double value(const rules::SpellRecord& s, int j, int level) {
    return rules::spell_value(s, j, level);
}

bool is_arrow(int spell) {
    return spell == kBowShot || spell == 1004 || spell == 1008 || spell == 1062;
}

}  // namespace

CreatureSpells::CreatureSpells(Combat& combat, GameSession& session) : c_(combat), s_(session) {}

void CreatureSpells::reset() {
    missiles_.clear();
    boosts_.clear();
    shown_.clear();
    pending_.clear();
    summoned_.clear();
    leaps_.clear();
    held_until_ = tend_at_ = 0;
}

void CreatureSpells::hold_hero(double seconds) {
    if (hero_held()) return;  // refused while a stone holds him
    held_until_ = now_ + seconds;
    s_.game().stop();
    c_.cancel();
}

bool CreatureSpells::boosted(uint32_t id) const {
    for (const Boost& b : boosts_)
        if (b.id == id && now_ < b.until) return true;
    return false;
}

std::vector<uint32_t> CreatureSpells::heroes() const {
    std::vector<uint32_t> out;
    if (!c_.hero_dead()) out.push_back(0);
    for (const Combat::RemoteHero& r : c_.remote_)
        if (!r.dead && r.has_block) out.push_back(Combat::kRemoteHeroBase + r.player);
    return out;
}

bool CreatureSpells::hero_point(uint32_t hero, double* x, double* y, int* floor) const {
    if (!hero) {
        const Hero& h = s_.game().hero();
        *x = h.x, *y = h.y, *floor = h.floor;
        return !c_.hero_dead();
    }
    const Combat::RemoteHero* r = c_.remote_hero(uint8_t(hero - Combat::kRemoteHeroBase));
    if (!r || r->dead) return false;
    *x = r->x, *y = r->y, *floor = r->floor;
    return true;
}

// 0x561860: the hero's magic defence v against X = (1 + c / 100) L, c the caster's Magic Lore curve:
// turned aside with v / (v + X).
bool CreatureSpells::defends(uint32_t caster, int caster_level) {
    const float v = c_.hero_block().magic_defence;
    if (v <= 0) return false;
    double lore = 0;
    if (const CreatureFight* f = c_.fight(caster))
        for (const rules::SkillSlot& s : f->block.skills)
            if (s.id == 14 && s.level > 0) lore = rules::skill_curve(c_.balance().curve(rules::bal::MK), s.level);
    const double x = (1.0 + 0.01 * lore) * caster_level;
    return double(c_.random().next() % 100) < 100.0 * v / (v + x);
}

void CreatureSpells::knock_hero(uint32_t caster, double units) {
    const Creature* c = c_.creature(caster);
    if (!c || hero_held() || units <= 0) return;
    const Hero& h = s_.game().hero();
    const double hx = h.x, hy = h.y, l = dist(c->x, c->y, hx, hy);
    if (l < 1.0) return;
    double x = hx, y = hy;
    for (int i = 1; 20.0 * i <= units; ++i) {
        const double step = 20.0 * i;
        const double nx = hx + (hx - c->x) / l * step, ny = hy + (hy - c->y) / l * step;
        if (!s_.terrain().walkable(unit_to_cell(nx), unit_to_cell(ny), h.floor)) break;
        x = nx, y = ny;
    }
    s_.game().stop();
    s_.game().move_hero(x, y);
}

// ---- The act ----------------------------------------------------------------------------------------------------

void CreatureSpells::act(Creature& c, CreatureFight& f) {
    const int spell = f.cast.spell;
    if (spell == 1059 || spell == 1066 || spell == 1067) {
        blow(c, f);
        return;
    }
    const int level = rules::npc_art_level(c_.balance(), f.level, f.block.boss, f.block.champion);
    const CreatureCast cast{c.id, spell, level, f.cast.x, f.cast.y, f.cast.floor};
    if (spell == 2 || spell == 7 || spell == 24 || spell == 43 || spell == 72)
        release_support(cast, c);
    else
        release(cast);
}

void CreatureSpells::release_support(const CreatureCast& cast, Creature& c) {
    const rules::SpellRecord* s = rules::known_spell(cast.spell);
    if (!s) return;
    if (cast.spell == 43) {
        raise_dead(c);
        return;
    }
    if (cast.spell == 72) {
        boost_sprinters(c, cast.level);
        return;
    }
    const CreatureFight* f = c_.fight(c.id);
    if (f && f->cast.aid == kHeroAid) {
        if (!c_.hero_dead()) c_.set_hero_health(c_.hero_health() + int(value(*s, 0, cast.level)));
        return;
    }
    if (cast.spell != 7) {
        if (f) shield(cast, f->cast.aid);
        return;
    }
    CreatureFight* friendly = f ? c_.ensure(f->cast.aid) : nullptr;
    const Creature* other = friendly ? c_.creature(friendly->id) : nullptr;
    if (!other || down(*friendly)) return;
    friendly->health = (std::min)(friendly->block.max_health, friendly->health + int(value(*s, 0, cast.level)));
    c_.arts_->fx_art_ = 7;
    c_.arts_->burst(other->x, other->y, other->floor, 0xff60ff60u, 60, 0.8);
    c_.arts_->fx_art_ = 0;
}

// 2 and 24 on a friend: the record's pairs for its first value in seconds, as on a hero (0x5B2600); 24 also
// burns about the friend once a second. ponytail: it deflects no arrows.
void CreatureSpells::shield(const CreatureCast& cast, uint32_t id) {
    const rules::SpellRecord* s = rules::known_spell(cast.spell);
    CreatureFight* f = c_.ensure(id);
    if (!s || !f || down(*f) || boosted(id)) return;
    const int level = cast.level;
    Boost b{id, now_ + value(*s, 0, level)};
    b.attack = 1.0f + float(rules::spell_pair(*s, rules::kPairAttack, level)) * 0.01f;
    b.defense = 1.0f + float(rules::spell_pair(*s, rules::kPairDefense, level)) * 0.01f;
    for (int k = 0; k < 4; ++k) b.resist[k] = float(rules::spell_pair(*s, rules::kPairResist + k, level));
    apply(b, 1.0f);
    boosts_.push_back(b);
    if (cast.spell != 24) return;
    Missile m;
    m.caster = cast.creature;
    m.spell = 24;
    m.level = f->level;
    m.floor = cast.floor;
    m.follow = id;
    m.radius = 120.0;
    m.rehit = 1.0;
    m.start = now_ + 1.0;
    m.until = b.until;
    spell_damage(24, level, m.damage);
    missiles_.push_back(m);
}

void CreatureSpells::apply(const Boost& b, float sign) {
    CreatureFight* f = c_.ensure(b.id);
    if (!f) return;
    f->block.attack *= sign > 0 ? b.attack : 1.0f / b.attack;
    f->block.defense *= sign > 0 ? b.defense : 1.0f / b.defense;
    for (size_t k = 0; k < 4; ++k) f->block.resistance[k] += sign * b.resist[k];
}

// 0x56A800: the record's damages times MagieAll of the level 5 L - 2; 0x56B130 then weighs the caster's level.
void CreatureSpells::spell_damage(int spell, int level, float (&damage)[4]) const {
    const rules::SpellRecord* s = rules::known_spell(spell);
    const float all = rules::level_band_factor(c_.balance(), 5 * level - 2, true);
    for (int k = 0; k < 4; ++k)
        damage[k] = s ? (std::min)(65534.0f, std::floor(float(rules::spell_pair(*s, k, level)) * all)) : 0.0f;
}

// 0x523220: a dead hostile creature of the caster's sector stands up whole; its next death gives no experience.
void CreatureSpells::raise_dead(const Creature& caster) {
    for (Creature& t : s_.population().creatures()) {
        if (t.gone || t.remote || t.id == caster.id || t.sector_x() != caster.sector_x() ||
            t.sector_y() != caster.sector_y())
            continue;
        const auto it = c_.fights_.find(t.id);
        if (it == c_.fights_.end() || !down(it->second) || !it->second.attackable ||
            caster_kind(t.type) == CasterKind::Mage)
            continue;
        const CreatureRecord* rec = s_.data().creatures.find(uint32_t(t.type));
        if (rec && rec->creature_class == 10) continue;
        CreatureFight& f = it->second;
        f.health = f.block.max_health;
        f.raised = true;
        c_.rise(t, f);
        c_.arts_->fx_art_ = 43;
        c_.arts_->burst(t.x, t.y, t.floor, 0xff80ff80u, 80, 0.8);
        c_.arts_->fx_art_ = 0;
        return;
    }
}

// 72: the mage is marked for 8 s (no second cast), the terror sprinters (211, 349) within 270 fight harder.
void CreatureSpells::boost_sprinters(const Creature& caster, int level) {
    boosts_.push_back({caster.id, now_ + 8.0});
    for (const Creature& t : s_.population().creatures()) {
        if (t.gone || (t.type != 211 && t.type != 349) || boosted(t.id) || dist(t.x, t.y, caster.x, caster.y) > 270.0)
            continue;
        CreatureFight* f = c_.ensure(t.id);
        if (!f || down(*f)) continue;
        Boost b{t.id, now_ + 20.0 + 6.0 * level};
        b.attack = b.defense = float(300 + 30 * level) / 100.0f;
        std::fill(std::begin(b.resist), std::end(b.resist), float(10 + 10 * level));
        apply(b, 1.0f);
        boosts_.push_back(b);
    }
}

// ---- What flies -------------------------------------------------------------------------------------------------

void CreatureSpells::release(const CreatureCast& cast) {
    const Creature* c = c_.creature(cast.creature);
    const CreatureFight* f = c_.fight(cast.creature);
    const rules::SpellRecord* s = rules::known_spell(cast.spell);
    if (!c || !f) return;
    Missile m;
    m.caster = cast.creature;
    m.spell = cast.spell;
    m.level = f->level;
    m.floor = cast.floor;
    m.harmless = cast.harmless;
    m.x = c->x;
    m.y = c->y;
    m.start = now_;
    m.foes = !f->hostile;
    if (cast.spell == 3 || cast.spell >= kSpit) {
        release_special(cast, *c, m);
        return;
    }
    if (!s) return;
    spell_damage(cast.spell, cast.level, m.damage);
    switch (cast.spell) {
        case 5:
        case 29:
        case 34:
        case 38:
        case 50:
        case 52:
        case 70:
            release_missiles(cast, *c, m);
            break;
        case 11:
        case 26:
        case 39:
        case 69:
        case 71:
            release_fields(cast, *c, m);
            break;
        default:
            release_spots(cast, *c, m);
            break;
    }
}

void CreatureSpells::release_missiles(const CreatureCast& cast, const Creature& c, Missile m) {
    const rules::SpellRecord& s = *rules::known_spell(cast.spell);
    const int level = cast.level;
    const double aim = std::atan2(cast.y - c.y, cast.x - c.x), far = dist(cast.x, cast.y, c.x, c.y);
    auto fly = [&](double angle, double speed, double life, double radius) {
        m.dx = std::cos(angle), m.dy = std::sin(angle);
        m.speed = speed;
        m.until = m.start + life;
        m.radius = radius;
        missiles_.push_back(m);
    };
    switch (cast.spell) {
        case 5:
            fly(aim, 130.0 + 8.0 * level, 2.0 + 0.5 * level, 50.0);
            break;
        case 29: {  // the fan of souls; each strike knocks back (strike)
            const int n = std::clamp(int(value(s, 0, level)), 1, 20);
            m.rehit = 1.0;
            for (int i = 0; i < n; ++i) fly(aim - 0.05 * n + 0.1 * (i + 1), 200.0, 2.0, 50.0);
            break;
        }
        case 34: {
            const int n = casting::count(s, 1, level, 20);
            const double d = std::clamp(far, 50.0, 300.0);
            m.rehit = 1.0;
            for (int i = 0; i < n; ++i) fly(aim + (15.0 / d) * (i + 1 - n / 2.0), 150.0, 3.0, 40.0);
            break;
        }
        case 38:
            m.rehit = 0.5;
            fly(aim, 100.0, 7.35, 25.0);
            break;
        case 52:
            fly(aim, 150.0, 2.0, 50.0);
            break;
        default:  // 50 and 70: charge at the caster, then home on the hero for 5 s
            m.start = now_ + (cast.spell == 50 ? 2.5 : 0.9);
            m.turn = 3.0;
            fly(aim, 250.0, 5.0, cast.spell == 50 ? 70.0 : 50.0);
            c_.arts_->sound(cast.spell == 50 ? 2084 : 708, c.x, c.y, c.floor);
            if (cast.spell == 50 && c.floor == s_.game().hero().floor)
                s_.shake().jolt(18, "a big demon's fire spell 50");  // 0x527716
            break;
    }
}

void CreatureSpells::add_spot(Missile m, const Spot& spot) {
    if (!s_.terrain().walkable(unit_to_cell(spot.x), unit_to_cell(spot.y), m.floor)) return;
    m.x = spot.x, m.y = spot.y;
    m.start = now_ + spot.delay;
    m.until = m.start + spot.lasts;
    missiles_.push_back(m);
}

// The spells with one spot: at the hero nearest to the order's point or at the point.
void CreatureSpells::release_spots(const CreatureCast& cast, const Creature& c, Missile m) {
    const rules::SpellRecord& s = *rules::known_spell(cast.spell);
    double hx = cast.x, hy = cast.y, best = 1e18;
    for (const uint32_t h : heroes()) {
        double x = 0, y = 0;
        int floor = 0;
        if (hero_point(h, &x, &y, &floor) && floor == m.floor && dist(x, y, cast.x, cast.y) < best)
            best = dist(x, y, cast.x, cast.y), hx = x, hy = y;
    }
    switch (cast.spell) {
        case 13:
        case 33:
        case 25:
        case 40:
            m.radius = 10.0;
            add_spot(m, {hx, hy});
            break;
        case 49: {  // the eye lasers: the demon's own strike, a beam of sparks to the hero
            m.radius = 10.0;
            add_spot(m, {hx, hy});
            const double aim = std::atan2(hy - c.y, hx - c.x), far = dist(hx, hy, c.x, c.y);
            c_.arts_->fx_art_ = 49;
            for (int i = 0; i * 53.666 < far; ++i)
                c_.arts_->burst(c.x + std::cos(aim) * i * 53.666, c.y + std::sin(aim) * i * 53.666, m.floor,
                                spell_color(49), 12, 0.3);
            c_.arts_->fx_art_ = 0;
            break;
        }
        case 15:
            m.rehit = 1.0;
            m.radius = 150.0;
            add_spot(m, {cast.x, cast.y, 0.0, value(s, 0, cast.level)});
            break;
        case 23:  // the purgatory wanders 40 a second after the hero
            m.rehit = 1.0;
            m.speed = 40.0;
            m.turn = 100.0;
            add_spot(m, {cast.x, cast.y, 0.0, value(s, 0, cast.level)});
            break;
        case 17:  // the light blades about the caster
            m.radius = 110.0;
            add_spot(m, {c.x, c.y});
            break;
        case 53:  // the goblins' ball lands after 2/3 s; where it strikes nobody it summons (tick)
            m.radius = 20.0;
            add_spot(m, {cast.x, cast.y, 2.0 / 3.0});
            break;
        default:
            break;
    }
}

// The spells with many spots about the point or along the line to it.
void CreatureSpells::release_fields(const CreatureCast& cast, const Creature& c, Missile m) {
    const rules::SpellRecord& s = *rules::known_spell(cast.spell);
    const int level = cast.level;
    auto unit = [&] { return double(c_.random().next() % 1000) / 1000.0; };
    switch (cast.spell) {
        case 11:  // ponytail: the fire circle stands where the original's flames circle
            m.rehit = 1.0;
            m.radius = 50.0;
            for (int i = 0; i < 5; ++i)
                add_spot(m, {c.x + std::cos(2 * kPi * i / 5) * 80.0, c.y + std::sin(2 * kPi * i / 5) * 80.0, 0.0, 3.0});
            break;
        case 26: {
            const int n = casting::count(s, 1, level, 16);
            m.radius = 65.0;
            for (int i = 0; i < n; ++i) {
                const double x = cast.x + 120.0 - unit() * 240.0, y = cast.y + 120.0 - unit() * 240.0;
                add_spot(m, {x, y, unit() * 0.8 + 500.0 / 800.0});
            }
            break;
        }
        case 39: {
            const int n = casting::count(s, 2, level, 10);
            m.rehit = 1.0;
            for (int i = 0; i < n; ++i) {
                const double x = cast.x + 75.0 - unit() * 150.0, y = cast.y + 75.0 - unit() * 150.0;
                add_spot(m, {x, y, 0.0, value(s, 1, level)});
            }
            break;
        }
        case 69:  // the rings of flames: the point, 8 at 160 and 12 at 320, a wave of 350 a second
            m.rehit = 1.0;
            m.radius = 90.0;
            add_spot(m, {cast.x, cast.y, 0.0, 1.75});
            for (const auto& [n, r] : {std::pair<int, double>{8, 160.0}, {12, 320.0}})
                for (int i = 0; i < n; ++i)
                    add_spot(m, {cast.x + std::cos(2 * kPi * i / n) * r, cast.y + std::sin(2 * kPi * i / n) * r,
                                 r / 350.0, 1.75});
            break;
        case 71: {  // the fan of flames: ten rows along the line, every third two points wider
            const int kind = fan_kind(c.type);
            for (int k = 0; k < 4; ++k)
                if (k != kind && c.type >= 185 && c.type <= 252) m.damage[k] = 0;
            m.rehit = 1.0;
            m.radius = 70.0;
            const double aim = std::atan2(cast.y - c.y, cast.x - c.x);
            for (int k = 0; k < 10; ++k)
                for (int j = -(k / 3); j <= k / 3; ++j) {
                    const double a = aim + 0.25 * j, r = 100.0 * k;
                    add_spot(m, {c.x + std::cos(a) * r, c.y + std::sin(a) * r, r / 550.0, 1.5});
                }
            break;
        }
        default:
            break;
    }
}

// ---- The tick ---------------------------------------------------------------------------------------------------

bool CreatureSpells::move(Missile& m, double dt) {
    if (m.turn > 0) {
        double best = 1e18, tx = 0, ty = 0;
        for (const uint32_t h : heroes()) {
            double x = 0, y = 0;
            int floor = 0;
            if (hero_point(h, &x, &y, &floor) && floor == m.floor && dist(x, y, m.x, m.y) < best)
                best = dist(x, y, m.x, m.y), tx = x, ty = y;
        }
        if (best < 1.0) return true;  // on the hero: a wandering flame stays
        if (best < 1e17) {
            const double now = std::atan2(m.dy, m.dx);
            double off = std::remainder(std::atan2(ty - m.y, tx - m.x) - now, 2 * kPi);
            if (m.dx != 0 || m.dy != 0) off = std::clamp(off, -m.turn * dt, m.turn * dt);
            m.dx = std::cos(now + off), m.dy = std::sin(now + off);
        }
    }
    m.x += m.dx * m.speed * dt;
    m.y += m.dy * m.speed * dt;
    return m.speed <= 0 || s_.terrain().walkable(unit_to_cell(m.x), unit_to_cell(m.y), m.floor);
}

// The hit chance and the damage: those of its record, else the caster's own strike or that of the thing thrown.
rules::StrikeResult CreatureSpells::roll_strike(const Missile& m, const CreatureFight& f,
                                                const rules::CombatBlock& defender) {
    rules::StrikeContext ctx;
    ctx.difficulty = c_.difficulty();
    ctx.defender_player = true;
    if (&defender == &c_.hero_block()) ctx.gold = s_.character().inventory().gold();
    std::copy(std::begin(m.damage), std::end(m.damage), ctx.fixed_damage.begin());
    // Without damages of its record the spell is the caster's own strike, with its hit chance.
    const bool own = m.damage[0] + m.damage[1] + m.damage[2] + m.damage[3] <= 0;
    const Creature* c = c_.creature(m.caster);
    ctx.spell = !own;
    ctx.attacker_weapon = own && c && c_.creature_weapon(*c) != 0;
    ctx.event_factor = m.factor;
    ctx.attack_factor = m.attack;
    rules::CombatBlock by = f.block;
    if (std::any_of(std::begin(m.thing_high), std::end(m.thing_high), [](float v) { return v > 0; })) {
        std::copy(std::begin(m.thing_low), std::end(m.thing_low), std::begin(by.damage_min));
        std::copy(std::begin(m.thing_high), std::end(m.thing_high), std::begin(by.damage_max));
        std::fill(std::begin(by.damage_factor), std::end(by.damage_factor), 1.0f);
    }
    const auto res = rules::resolve_strike(c_.balance(), c_.random(), by, defender, ctx);
    if (res.gold_spent) s_.character().inventory().spend_gold(res.gold_spent);
    return res;
}

void CreatureSpells::missed(const Missile& m, uint32_t hero, uint32_t profile) {
    double x = 0, y = 0;
    int floor = 0;
    if (creature_art(m.spell) && hero_point(hero, &x, &y, &floor))
        c_.emit(CombatEvent::Kind::Parade, m.caster, hero, 0, x, y, floor, profile, 2);
}

bool CreatureSpells::strike(const Missile& m, uint32_t hero) {
    const CreatureFight* f = c_.fight(m.caster);
    const Creature* c = c_.creature(m.caster);
    if (!f || !c || m.harmless) return false;
    Combat::HeroHit hit;
    hit.attacker = m.caster;
    hit.attacker_level = m.level;
    hit.spell = turnable(m.spell) ? m.spell : 0;
    hit.profile = c_.creature_weapon_profile(*c);
    if (is_arrow(m.spell)) hit.weapon_class = 7;  // the light shield of the Seraphim (22) turns it aside
    if (m.spell == 25 || m.spell == 40) {
        hit.hold = 3.0;  // a creature's stone and cage, whatever its level
    } else {
        const Combat::RemoteHero* r = hero ? c_.remote_hero(uint8_t(hero - Combat::kRemoteHeroBase)) : nullptr;
        if (hero && !r) return false;
        const rules::StrikeResult res = roll_strike(m, *f, r ? r->block : c_.hero_block());
        if (!res.hit) {
            missed(m, hero, hit.profile);
            return true;
        }
        hit.damage = res.damage;
        // 29: a hero under 0.4 caster levels plus 5 spell levels is pushed by the first value instead.
        const rules::SpellRecord* s = m.spell == 29 ? rules::known_spell(29) : nullptr;
        const int sl = rules::npc_art_level(c_.balance(), m.level, f->block.boss, f->block.champion);
        if (s && double(r ? r->block.level : c_.hero_level()) < 0.4 * m.level + 5.0 * sl) {
            hit.damage = 0;
            hit.knock = value(*s, 1, sl);
            hit.hold = 3.0;
        }
    }
    if (!hero)
        c_.apply_remote_hit(hit);
    else if (c_.hero_hit_hook_)
        c_.hero_hit_hook_(uint8_t(hero - Combat::kRemoteHeroBase), hit);
    return true;
}

void CreatureSpells::strike_area(Missile& m) {
    if (m.foes) {
        strike_foes(m);
        return;
    }
    bool any = false;
    for (const uint32_t h : heroes()) {
        double x = 0, y = 0;
        int floor = 0;
        if (hero_point(h, &x, &y, &floor) && floor == m.floor && dist(x, y, m.x, m.y) <= m.radius + kBody)
            any = strike(m, h) || any;
    }
    if (!any) return;
    if (m.spell == 70) c_.arts_->sound(2001, m.x, m.y, m.floor);
    c_.arts_->fx_art_ = uint16_t(m.spell);
    c_.arts_->burst(m.x, m.y, m.floor, spell_color(m.spell), 45, 0.35);
    c_.arts_->fx_art_ = 0;
    if (m.rehit > 0) {
        m.next = now_ + m.rehit;
    } else {
        m.until = now_;
        m.next = 1e18;
    }
}

void CreatureSpells::advance(Missile& m, double dt) {
    const Creature* on = m.follow ? c_.creature(m.follow) : nullptr;
    if (on) m.x = on->x, m.y = on->y;
    const CreatureFight* bearer = on ? c_.fight(m.follow) : nullptr;
    if ((m.follow && (!on || (bearer && down(*bearer)))) || !move(m, dt))
        m.until = now_;
    else if (now_ >= m.next && !m.harmless)
        strike_area(m);
    // The goblins' ball that struck nobody brings a goblin where it landed.
    const Creature* c =
        m.spell == 53 && !m.harmless && now_ >= m.until && m.next < 1e17 ? c_.creature(m.caster) : nullptr;
    if (c) pending_.push_back({0, summoned_type(c->type, c_.random().next() % 2 != 0), m.level, m.x, m.y, m.floor});
}

// A meteor and the ball of the bomb trap shake the screen where they strike the ground (0x786866, 0x79E870).
void CreatureSpells::landed(const Missile& m) {
    if (m.floor != s_.game().hero().floor) return;
    if (m.spell == 26) s_.shake().quake(30, "a creature's meteor 26");
    if (m.spell == 1049) s_.shake().quake(21, "a creature's bomb trap 1049");
}

void CreatureSpells::tick(double dt) {
    now_ += dt;
    spawn_pending();
    if (now_ >= tend_at_) {
        tend_at_ = now_ + 0.5;
        tend_allies();
    }
    for (size_t i = 0; i < shown_.size();) {
        if (shown_[i].at > now_) {
            ++i;
            continue;
        }
        release(shown_[i].cast);
        shown_.erase(shown_.begin() + std::ptrdiff_t(i));
    }
    tick_leaps();
    for (Missile& m : missiles_) {
        if (now_ < m.start) continue;
        if (now_ - dt < m.start) landed(m);
        advance(m, dt);
    }
    missiles_.erase(
        std::remove_if(missiles_.begin(), missiles_.end(), [&](const Missile& m) { return now_ >= m.until; }),
        missiles_.end());
    for (const Boost& b : boosts_)
        if (now_ >= b.until) apply(b, -1.0f);
    boosts_.erase(std::remove_if(boosts_.begin(), boosts_.end(), [&](const Boost& b) { return now_ >= b.until; }),
                  boosts_.end());
    draw();
}

// The hero's arts keep the sights: it draws and ages them, its tick drops these again before the next of ours.
void CreatureSpells::draw() {
    for (const Missile& m : missiles_) {
        if (now_ < m.start) continue;
        ArtVisual v;
        v.kind = m.speed > 0 ? ArtVisual::Kind::Bolt : ArtVisual::Kind::Ring;
        v.x = m.x;
        v.y = m.y;
        v.floor = m.floor;
        v.radius = m.speed > 0 ? 10 : m.radius;
        v.color = spell_color(m.spell);
        v.age = now_;
        v.art = uint16_t(m.spell);
        v.height = s_.terrain().stand_height(v.x, v.y, v.floor);
        c_.arts_->visuals_.push_back(v);
    }
}

// ---- A player of a network game ---------------------------------------------------------------------------------

void CreatureSpells::show(const CreatureCast& cast) {
    const Creature* c = c_.creature(cast.creature);
    CreatureFight* f = c ? c_.ensure(cast.creature) : nullptr;
    if (!f) return;
    f->cast.spell = cast.spell;  // the host's states say "strike", this says which motion
    const CastClip clip = cast_clip(*c, *f, cast.spell, {cast.x, cast.y});
    f->cast.slot = clip.slot;
    shown_.push_back({cast, now_ + clip.act * clip.motion.duration / f->strike_rate});
    shown_.back().cast.harmless = true;
}

}  // namespace sacred::game
