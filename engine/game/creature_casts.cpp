// Who casts which spell and when (docs/combat/creature-spells.md): the marks by type (0x43C540), the casters' part of
// the fight's specials (0x4D4E50), the magicians' chooser (0x4D31C0) and the start of a cast (0x51E110). Read in the
// GOG Exe 2.28; the rolls of the specials follow OpenSacred docs/re/ai.md "The creatures' spells" (not checked here).
#include <algorithm>
#include <cmath>

#include "game/actor_ai.h"
#include "game/actors.h"
#include "game/arts.h"
#include "game/creature_spells.h"
#include "game/game.h"
#include "game/session.h"
#include "game/terrain.h"
#include "gamedata/gamedata.h"

namespace sacred::game {
namespace {

constexpr double kCastRange = 1500.0;  // farther out the casters come on like everyone else
constexpr double kBandWalk = 270.0;    // the band's walk ends this far from the target
constexpr double kCastRate = 1.2;      // the clips' cast speed (+0x3E / 100)
constexpr double kRadians = 3.14159265358979323846 / 180.0;

double dist(double ax, double ay, double bx, double by) {
    return std::hypot(ax - bx, ay - by);
}
bool fights(const CreatureFight& f) {
    return f.hostile && (f.phase == CreatureFight::Phase::Engaged || f.phase == CreatureFight::Phase::Strike);
}
void halt(Creature& c) {
    c.way.clear();
    c.way_floor.clear();
    c.next = 0;
    c.stride = Stride::Stand;
}
void face(Creature& c, double x, double y) {
    const double dx = x - c.x, dy = y - c.y, l = std::hypot(dx, dy);
    if (l < 1e-6) return;
    c.dir_x = dx / l;
    c.dir_y = dy / l;
}

// The mummies', magic skeletons' and orc shaman's one spell (0x4D4E50, the case of the mark 1).
int low_spell(int32_t type) {
    switch (type) {
        case 48:
        case 80:
            return 5;
        case 66:
            return 13;
        case 67:
            return 26;
        default:
            return 29;  // 44, 64, 65
    }
}

}  // namespace

CasterKind caster_kind(int32_t type) {
    // the ice druid (141) and the prince's guards cage as the magicians do
    static const struct {
        CasterKind kind = CasterKind::None;
        std::initializer_list<int32_t> types;
    } kinds[] = {
        {CasterKind::Low, {44, 48, 64, 65, 66, 67, 80}},
        {CasterKind::Dragon, {52, 74, 88, 100, 101, 102, 103}},
        {CasterKind::BigDemon, {53, 94}},
        {CasterKind::IceElf, {140}},
        {CasterKind::GodsChild, {145}},
        {CasterKind::Guard, {184, 249}},
        {CasterKind::Prince, {185, 250, 251, 252}},
        {CasterKind::CageOnly, {141, 187, 205, 206, 207, 208, 253, 254, 255, 330, 331, 332}},
        {CasterKind::Mage, {105, 127, 143, 144, 182, 183, 212, 216, 258, 262, 263,
                            264, 265, 266, 267, 268, 269, 270, 311, 312, 693, 700}},
    };
    for (const auto& k : kinds)
        if (std::find(k.types.begin(), k.types.end(), type) != k.types.end()) return k.kind;
    return CasterKind::None;
}

int cast_slot(int spell, int32_t type) {
    const CasterKind kind = caster_kind(type);
    if (kind == CasterKind::Dragon) return 81;
    if (type == 182 || type == 183) return 154;
    if (type == 140 && (spell == 13 || spell == 15 || spell == 22)) return 147;
    if (type == 141 && spell == 17) return 154;
    switch (spell) {
        case 5:
        case 29:
        case 33:
            return 155;
        case 7:
            return 161;
        case 13:
        case 40:
            return 158;
        case 24:
        case 38:
            return 162;
        case 39:
            return 159;
        case 49:
            return 144;
        case 50:
            return 145;
        case 53:
            return 84;
        case 17:
        case 22:
        case 25:
        case 26:
        case 34:
            return 157;
        default:
            return 154;  // 15, 23, 43, 52, 69 to 72
    }
}

double cast_share(int spell) {
    switch (spell) {
        case 2:
            return 0.56;
        case 3:
            return 0.9;
        case 5:
        case 52:
        case 53:
            return 0.66;
        case 7:
        case 13:
        case 26:
        case 72:
            return 0.5;
        case 15:
            return 0.65;
        case 17:
        case 22:
        case 25:
            return 0.35;
        case 23:
            return 0.6;
        case 24:
        case 38:
            return 0.7;
        case 29:
            return 0.66;
        case 33:
            return 0.65;
        case 34:
            return 0.73;
        case 39:
        case 40:
            return 0.8;
        case 43:
            return 0.9;
        case 49:
            return 0.64;
        case 50:
            return 0.78;
        case 69:
            return 0.44;
        case 70:
            return 0.95;
        case 71:
            return 0.2;
        default:
            return 0.5;
    }
}

bool CreatureSpells::target_point(const CreatureFight& f, double* x, double* y) const {
    if (!f.target) {
        const Hero& h = s_.game().hero();
        *x = h.x;
        *y = h.y;
        return true;
    }
    return c_.remote_target_point(f.target, x, y);
}

int CreatureSpells::hostiles(bool casters_only) const {
    int n = 0;
    for (const auto& [id, f] : c_.fights_) {
        if (!fights(f) || (f.target && !Combat::is_remote_hero_id(f.target))) continue;
        const Creature* c = c_.creature(id);
        if (c && (!casters_only || caster_kind(c->type) == CasterKind::Mage)) ++n;
    }
    return n;
}

// +0x24D: now + floor((6 + rand() % 3 + k) (1 - level / 300) b) seconds, bosses and champions b = 0.8. Anducar, his
// demon and the god have none in effect.
void CreatureSpells::set_deadline(const Creature& c, CreatureFight& f) {
    if (c.type == 144 || c.type == 182 || c.type == 183) return;
    const double k = 6.0 + double(c_.random().next() % 3) + hostiles(true);
    const double b = f.block.boss || f.block.champion ? 0.8 : 1.0;
    f.cast.ready = now_ + std::floor((std::max)(0.0, k * (1.0 - f.level / 300.0) * b));
}

void CreatureSpells::start(Creature& c, CreatureFight& f, int spell, SpellAim at) {
    halt(c);
    face(c, at.x, at.y);
    const MotionTiming m = c_.timing(c.type, FightMotion::Slot, 0, cast_slot(spell, c.type));
    const double len = m.duration / kCastRate;
    f.phase = CreatureFight::Phase::Strike;
    f.phase_time = 0;
    f.strike_rate = kCastRate;
    f.strike_len = len;
    f.hit_at = (1.0 - cast_share(spell)) * len;  // the act once less than the share of the clip is left
    f.hit_done = false;
    f.chained = false;
    f.hit_clip = -1;
    f.cast.spell = spell;
    f.cast.x = at.x;
    f.cast.y = at.y;
    f.cast.moves = 0;
    f.cast.after = true;
    set_deadline(c, f);
    if (cast_hook_) cast_hook_({c.id, spell, f.level, at.x, at.y, c.floor});
}

bool CreatureSpells::cast_on_hero(Creature& c, CreatureFight& f, int spell) {
    double x = 0, y = 0;
    if (!target_point(f, &x, &y)) return false;
    f.cast.aid = 0;
    start(c, f, spell, {x, y});
    return true;
}

// The stone (25) or the cage (40) at a hero who is far enough, not above the caster's level and not held already.
bool CreatureSpells::cage(Creature& c, CreatureFight& f, double d, int spell) {
    const int min_level = spell == 25 ? 5 : 7;
    if (d < 400.0 || d > kCastRange || hero_held() || f.level <= min_level || f.level < c_.hero_level()) return false;
    if (c_.random().next() % uint32_t(hostiles(true) + 4) != 2) return false;
    double x = 0, y = 0;
    if (!target_point(f, &x, &y) || !c_.sees_cell(c, unit_to_cell(x), unit_to_cell(y))) return false;
    return cast_on_hero(c, f, spell);
}

// Too near after a cast or too far: walk to 270 from the target, at most limit times between casts.
bool CreatureSpells::band(Creature& c, CreatureFight& f, double d, const Band& keep) {
    const bool near = f.cast.after && d < keep.near_after;
    f.cast.after = false;
    if ((!near && d <= keep.far_away) || f.cast.moves >= keep.limit) return false;
    double tx = 0, ty = 0;
    if (!target_point(f, &tx, &ty)) return false;
    const double l = (std::max)(1.0, d);
    const double x = tx + (c.x - tx) / l * kBandWalk, y = ty + (c.y - ty) / l * kBandWalk;
    ++f.cast.moves;
    return s_.brain().order_walk(c, x, y, Stride::Walk);
}

// Runs to a point radius about its target and stands there.
bool CreatureSpells::run_about(Creature& c, CreatureFight& f, double radius, int stand) {
    double tx = 0, ty = 0;
    if (!target_point(f, &tx, &ty)) return false;
    const double a = double(c_.random().next() % 360) * kRadians;
    s_.brain().order_walk(c, tx + std::cos(a) * radius, ty + std::sin(a) * radius, Stride::Run);
    f.cast.stand = stand;
    return true;
}

// The mark 1: holds the hero from afar, keeps a band of 240 to 300, casts its one spell, else runs about or stands.
bool CreatureSpells::decide_low(Creature& c, CreatureFight& f, double d, int reach) {
    if (cage(c, f, d, 25)) return true;
    if (hostiles(false) <= 1 && d <= reach + 15.0 && c_.random().next() % 3 == 0) return false;  // hand to hand
    if (c.moving()) return true;
    if (band(c, f, d, {240.0, 300.0, 25})) return true;
    double x = 0, y = 0;
    if (!target_point(f, &x, &y)) return false;
    const bool sight = c_.sees_cell(c, unit_to_cell(x), unit_to_cell(y));
    if (c_.random().next() % 3 == 2 && sight && ready(f)) return cast_on_hero(c, f, low_spell(c.type));
    if (c_.random().next() % 3 == 2 && ready(f)) {
        set_deadline(c, f);
        return run_about(c, f, 280.0, 0);
    }
    face(c, x, y);
    f.cast.stand = 10;
    return true;
}

// 0x4D31C0: the spell of a magician's type. 3 (the bear) is not built, the fireball stands in.
int CreatureSpells::mage_spell(int32_t type) const {
    const bool odd = c_.random().next() % 2 != 0;
    switch (type) {
        case 105:
            return odd ? 38 : 34;
        case 127:
        case 143:
        case 144:
            return 53;
        case 182:
            return odd ? 52 : 5;
        case 183:
            return odd ? 52 : 69;
        case 212:
            return 72;
        case 216:
        case 265:
            return 39;
        case 262:
            return 34;
        case 263:
            return c_.random().next() % 5 != 1 ? 43 : 5;
        case 264:
            return c_.random().next() % 5 != 1 ? 5 : 43;
        case 266:
            return c_.random().next() % 3 != 0 ? 5 : 40;
        case 267:
        case 270:
            return 26;
        case 268:
            return 23;
        case 269:
            return 13;
        case 311:
            return odd ? 26 : 34;
        case 312:
            return odd ? 23 : 34;
        case 693:
            return odd ? 39 : 5;
        case 700:
            return 52;
        default:
            return 5;  // 258
    }
}

// Now and then (30 of 101, the priestess and the priest 60) a magician heals a friend within 700 who is under three
// quarters of his health. The shields (2, 24) are not built.
bool CreatureSpells::aid(Creature& c, CreatureFight& f) {
    const int32_t t = c.type;
    if (t == 127 || t == 143 || t == 144 || t == 182 || t == 183 || t == 212) return false;
    if (c_.random().next() % 101u >= (t == 311 || t == 312 ? 60u : 30u)) return false;
    uint32_t friend_id = 0;
    for (const auto& [id, o] : c_.fights_) {
        if (id == c.id || !o.hostile || o.health <= 0 || o.health * 4 >= o.block.max_health * 3) continue;
        const Creature* other = c_.creature(id);
        if (!other || other->gone || dist(c.x, c.y, other->x, other->y) >= 700.0) continue;
        if (!friend_id || id < friend_id) friend_id = id;  // the map has no order
    }
    const Creature* other = friend_id ? c_.creature(friend_id) : nullptr;
    if (!other) return false;
    f.cast.aid = friend_id;
    start(c, f, 7, {other->x, other->y});
    return true;
}

// The mark 8: the cage from afar, a band of 350 to 600, a cast in one decision of three.
bool CreatureSpells::decide_mage(Creature& c, CreatureFight& f, double d) {
    const bool anducar = c.type == 182 || c.type == 183;
    if (!anducar && cage(c, f, d, 40)) return true;
    if (!c.moving() && band(c, f, d, {350.0, 600.0, 20})) return true;
    double x = 0, y = 0;
    if (!target_point(f, &x, &y)) return false;
    const bool sight = c_.sees_cell(c, unit_to_cell(x), unit_to_cell(y));
    const bool may = ready(f) || anducar || c.type == 144;
    const bool fought = c_.hero().target == c.id && c_.random().next() % 3 == 0;
    if (sight && may && (c_.random().next() % 3 == 1 || fought)) {
        const int spell = mage_spell(c.type);
        if (spell == 72 && boosted(c.id)) return true;
        return aid(c, f) || cast_on_hero(c, f, spell);
    }
    if (c.moving()) return true;
    face(c, x, y);
    if (d > 399.0 && sight && c_.random().next() % (may ? 3 : 10) != 1) return true;  // stays
    return run_about(c, f, c.type == 183 ? 700.0 : 300.0, 3);
}

// The big demons cast without a deadline: coming on from 371 away, and in one of three decisions hand to hand.
bool CreatureSpells::decide_demon(Creature& c, CreatureFight& f, double d, int reach) {
    if (d >= 371.0) {
        if (c_.random().next() % 101 >= 5) return false;
        return cast_on_hero(c, f, d > 500.0 || c_.random().next() % 5 == 0 ? 49 : 50);
    }
    if (d > reach + 15.0 || c_.random().next() % 3 != 0) return false;
    return cast_on_hero(c, f, c_.random().next() % 3 != 0 ? 49 : 50);
}

// The casters with a mark of their own; false: they fight hand to hand.
bool CreatureSpells::decide_special(Creature& c, CreatureFight& f, double d, int reach) {
    double x = 0, y = 0;
    if (!target_point(f, &x, &y)) return false;
    const auto sight = [&] { return c_.sees_cell(c, unit_to_cell(x), unit_to_cell(y)); };
    switch (caster_kind(c.type)) {
        case CasterKind::Prince:  // the fan of flames beyond reach + 30
            return d > reach + 30.0 && c_.random().next() % 2 != 0 && cast_on_hero(c, f, 71);
        case CasterKind::Guard:
            return c_.random().next() % 3 == 1 && ready(f) && sight() && cast_on_hero(c, f, 70);
        case CasterKind::CageOnly:
            return cage(c, f, d, 40);
        case CasterKind::IceElf: {  // lightning 6 of 9, holy light 2 of 9 (the shield on itself is not built)
            if (d > reach + 30.0 || !ready(f) || c_.random().next() % 3 != 1) return false;
            const uint32_t r = c_.random().next() % 9;
            return r < 8 && cast_on_hero(c, f, r < 6 ? 13 : 15);
        }
        case CasterKind::GodsChild:  // the chain lightning 3 of 4, else the lightning
            return d <= reach + 30.0 && c_.random().next() % 3 == 1 &&
                   cast_on_hero(c, f, c_.random().next() % 4 != 0 ? 33 : 13);
        default:
            return false;
    }
}

bool CreatureSpells::decide(Creature& c, CreatureFight& f, double d, int reach) {
    const CasterKind kind = caster_kind(c.type);
    // The spells strike the heroes alone; against a creature the casters fight hand to hand.
    if (kind == CasterKind::None || d > kCastRange || (f.target && !Combat::is_remote_hero_id(f.target))) return false;
    if (f.cast.stand > 0) {
        --f.cast.stand;
        halt(c);
        return true;
    }
    switch (kind) {
        case CasterKind::Low:
            return decide_low(c, f, d, reach);
        case CasterKind::Mage:
            return decide_mage(c, f, d);
        case CasterKind::Dragon:  // meteors beyond reach + 500, one decision of two, then 10 ticks standing
            if (d <= reach + 500.0 || c_.random().next() % 2 == 0 || !cast_on_hero(c, f, 26)) return false;
            f.cast.stand = 10;
            return true;
        case CasterKind::BigDemon:
            return decide_demon(c, f, d, reach);
        default:
            return decide_special(c, f, d, reach);
    }
}

}  // namespace sacred::game
