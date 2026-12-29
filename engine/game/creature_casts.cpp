// Who casts which spell and when (docs/combat/creature-spells.md): the marks by type (0x43C540), the casters' part of
// the fight's specials (0x4D4E50), the magicians' chooser (0x4D31C0) and the start of a cast (0x51E110). Read in the
// GOG Exe 2.28; the rolls of the specials follow OpenSacred docs/re/ai.md "The creatures' spells" (not checked here).
// The specials of single types are in creature_specials.cpp.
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
#include "rules/arts.h"

namespace sacred::game {
namespace {

constexpr double kCastRange = 1500.0;  // farther out the casters come on like everyone else
constexpr double kBandWalk = 270.0;    // the band's walk ends this far from the target
constexpr double kCastRate = 1.2;      // the clips' cast speed (+0x3E / 100)
constexpr double kRadians = 3.14159265358979323846 / 180.0;

using casting::dist;
using casting::face;
using casting::fights;
using casting::halt;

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

namespace casting {
bool fights(const CreatureFight& f) {
    return f.hostile && (f.phase == CreatureFight::Phase::Engaged || f.phase == CreatureFight::Phase::Strike);
}
double dist(double ax, double ay, double bx, double by) {
    return std::hypot(ax - bx, ay - by);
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
int count(const rules::SpellRecord& s, int k, int level, int most) {
    const double a = s.value_base[0] + double(s.value_step[0]) * level;
    const double b = s.value_base[k] + double(s.value_step[k]) * level;
    return std::clamp(int(std::floor(b > 0 ? a / b : 1.0)), 1, most);
}
}  // namespace casting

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
        {CasterKind::CageOnly, {187, 205, 206, 207, 208, 253, 254, 255, 330, 331, 332}},
        {CasterKind::IceDruid, {141}},
        {CasterKind::BlackMage, {271}},
        {CasterKind::Trapper, {34, 81}},
        {CasterKind::Sharifa, {697}},
        {CasterKind::Spider, {55, 75, 348}},
        {CasterKind::Flower, {186, 333}},
        {CasterKind::IceChampion, {146}},
        {CasterKind::MiniMummy, {192, 329, 342, 343, 363}},
        {CasterKind::Dryad, {218, 219}},
        {CasterKind::HellGolem, {204, 350}},
        {CasterKind::Fetzer, {202, 344}},
        {CasterKind::Queen, {247, 354}},
        {CasterKind::Mage, {105, 127, 143, 144, 182, 183, 212, 216, 258, 262, 263,
                            264, 265, 266, 267, 268, 269, 270, 311, 312, 693, 700}},
    };
    for (const auto& k : kinds)
        if (std::find(k.types.begin(), k.types.end(), type) != k.types.end()) return k.kind;
    return CasterKind::None;
}

uint8_t scripted_spell(std::string_view name) {
    static const struct {
        std::string_view name;
        uint8_t spell;
    } names[] = {
        {"ECS_TELEPORT", 1},         {"ECS_SUPERFLUID", 4},    {"ECS_FIRESTRIKE", 5},
        {"ECS_PENTAGRAMMKILLER", 6}, {"ECS_HEALING", 7},       {"ECS_KUGELBLITZ", 8},
        {"ECS_FIRECIRCLE", 11},      {"ECS_GROUNDPOISON", 12}, {"ECS_LIGHTNING_STRIKE", 13},
        {"ECS_FREEZE", 14},          {"ECS_HOLYLIGHT", 15},    {"ECS_HOLYSHIELD", 22},
        {"ECS_FIRESKIN", 24},        {"ECS_METEOR", 26},       {"ECS_TWISTER", 28},
        {"ECS_WINDSTRIKE", 29},      {"ECS_FLASH", 33},        {"ECS_ICEBULLETS", 34},
        {"ECS_CIRCLEOFICE", 35},     {"ECS_CHANGELING", 36},   {"ECS_BUBBLETRAP", 38},
        {"ECS_KILLERPLANTS", 39},    {"ECS_PLANTCAGE", 40},    {"ECS_LOSTSOULS", 41},
        {"ECS_NATUREHEALING", 42},   {"ECS_REANIMATE", 43},
    };
    if (name.empty()) return 0;
    for (const auto& n : names)
        if (n.name == name) return n.spell;
    return name.substr(0, 13) == "ECS_BIGSUMMON" ? 3 : 255;
}

// 0x426F60.
int32_t summoned_type(int32_t caster, bool odd) {
    if (caster == 258 || (caster >= 262 && caster <= 271)) return odd ? 567 : 543;
    switch (caster) {
        case 312:
            return odd ? 70 : 68;
        case 127:
            return odd ? 118 : 76;
        case 105:
        case 325:
            return 587;
        case 143:
            return 142;
        case 144:
            return 145;
        default:
            return 545;
    }
}

int cast_slot(int spell, int32_t type) {
    const CasterKind kind = caster_kind(type);
    if (kind == CasterKind::Flower) return 145;
    if (spell == kBreath || spell == kSpit || spell == kShot || spell == kYoung) return 79;
    if (spell == 1049 || spell == 1052) return 84;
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
        case 3:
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
        case kSpit:
        case kShot:
            return 0.6;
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
    if (Combat::is_remote_hero_id(f.target)) return c_.remote_target_point(f.target, x, y);
    const Creature* t = c_.creature(f.target);  // an ally's foe
    if (!t) return false;
    *x = t->x;
    *y = t->y;
    return true;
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

// A spell acts once less than its share of the clip is left.
CreatureSpells::CastClip CreatureSpells::cast_clip(const Creature& c, const CreatureFight& f, int spell, SpellAim at) {
    if (creature_art(spell)) return art_clip(c, f, spell, at);
    return {0, c_.timing(c.type, FightMotion::Slot, 0, cast_slot(spell, c.type)), kCastRate, 1.0 - cast_share(spell)};
}

void CreatureSpells::start(Creature& c, CreatureFight& f, int spell, SpellAim at) {
    halt(c);
    face(c, at.x, at.y);
    const CastClip clip = cast_clip(c, f, spell, at);
    const double len = clip.length();
    f.phase = CreatureFight::Phase::Strike;
    f.phase_time = 0;
    f.strike_rate = clip.rate;
    f.strike_len = len;
    f.hit_at = clip.act * len;
    if (spell == kBreath) f.strike_len = 4.0, f.hit_at = 0;  // the breath lasts 4 s, its fires from 1.5 s on
    f.hit_done = false;
    f.chained = false;
    f.hit_clip = -1;
    f.cast.spell = spell;
    f.cast.slot = clip.slot;
    f.cast.blows = f.cast.wanted = 0;
    f.cast.x = at.x;
    f.cast.y = at.y;
    f.cast.moves = 0;
    f.cast.after = true;
    if (!creature_art(spell)) set_deadline(c, f);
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

namespace {

// The magician types whose chooser is their own: no script's spell and no aid (0x4D31C0).
bool keeps_own(int32_t type) {
    return type == 127 || type == 143 || type == 144 || type == 182 || type == 183 || type == 212;
}

// The type's spell; with of > 1 it is other when rand() % of is hit.
struct TypeSpell {
    int32_t type;
    int spell, other;
    uint32_t of, hit;
};
constexpr TypeSpell kTypeSpells[] = {
    {105, 34, 38, 2, 1}, {127, 53, 53, 1, 0}, {143, 53, 53, 1, 0}, {144, 53, 53, 1, 0}, {182, 5, 52, 2, 1},
    {183, 69, 52, 2, 1}, {212, 72, 72, 1, 0}, {216, 39, 39, 1, 0}, {262, 34, 34, 1, 0}, {263, 43, 3, 5, 1},
    {264, 3, 43, 5, 1},  {265, 39, 39, 1, 0}, {266, 5, 40, 3, 0},  {267, 26, 26, 1, 0}, {268, 23, 23, 1, 0},
    {269, 13, 13, 1, 0}, {270, 26, 26, 1, 0}, {311, 34, 26, 2, 1}, {312, 34, 23, 2, 1}, {693, 5, 39, 2, 1},
    {700, 52, 52, 1, 0},
};

// The type's spell, 5 for 258 and whoever is not in the table; a roll of rand() % of where the type has two.
const TypeSpell& type_spell(int32_t type) {
    static constexpr TypeSpell kUnlisted{0, 5, 5, 1, 0};
    for (const TypeSpell& t : kTypeSpells)
        if (t.type == type) return t;
    return kUnlisted;
}
// The chooser's own swaps of a script's spell.
int swapped(int spell) {
    if (spell == 4 || (spell >= 30 && spell <= 33)) return 13;
    return spell == 35 ? 11 : spell;
}

}  // namespace

// 0x4D31C0: the spell of a magician's type, or the one a script gave it (+0x2B6); the chooser turns 4, 30, 32 and
// 33 into 13 and 35 into 11. Without either, or beyond the spells, a random one of 5, 3, 34 and 43. Who has a
// summoned creature alive casts no second one.
int CreatureSpells::mage_spell(const Creature& c) {
    const auto roll = [&](uint32_t n) { return c_.random().next() % n; };
    const TypeSpell& t = type_spell(c.type);
    int spell = !keeps_own(c.type) && c.spell ? swapped(c.spell) : 0;
    if (!spell) spell = t.of > 1 && roll(t.of) == t.hit ? t.other : t.spell;
    if (spell > 72) spell = roll(4) == 0 ? 5 : roll(5) == 1 ? 3 : roll(2) != 0 ? 34 : 43;
    if (spell == 3 && summoned_alive(c.id)) spell = roll(5) != 1 ? 5 : 43;
    return spell;
}

// Now and then (30 of 101, the priestess and the priest 60) a magician helps a friend within 700: the heal for one
// under three quarters of his health, else a shield for one who fights, the fire skin in two of three.
bool CreatureSpells::aid(Creature& c, CreatureFight& f) {
    const int32_t t = c.type;
    if (keeps_own(t)) return false;
    if (c_.random().next() % 101u >= (t == 311 || t == 312 ? 60u : 30u)) return false;
    uint32_t hurt = 0, fighting = 0;
    for (const auto& [id, o] : c_.fights_) {
        if (id == c.id || o.hostile != f.hostile || o.health <= 0 || o.phase == CreatureFight::Phase::Dead) continue;
        const Creature* other = c_.creature(id);
        if (!other || other->gone || dist(c.x, c.y, other->x, other->y) >= 700.0) continue;
        // the lowest id, the map has no order
        if (o.health * 4 < o.block.max_health * 3 && (!hurt || id < hurt)) hurt = id;
        if (fights(o) && !boosted(id) && (!fighting || id < fighting)) fighting = id;
    }
    const uint32_t who = hurt ? hurt : fighting;
    const Creature* other = who ? c_.creature(who) : nullptr;
    if (!other) return false;
    f.cast.aid = who;
    start(c, f, hurt ? 7 : c_.random().next() % 3 != 0 ? 24 : 2, {other->x, other->y});
    return true;
}

// A scripted heal or shield: on the friend with the least share of his health for 7, else on itself.
void CreatureSpells::set_aid(const Creature& c, CreatureFight& f, int spell) {
    uint32_t who = c.id;
    double least = double(f.health) / (std::max)(1, f.block.max_health);
    for (const auto& [id, o] : c_.fights_) {
        const Creature* other = spell == 7 && o.hostile == f.hostile && o.health > 0 ? c_.creature(id) : nullptr;
        if (!other || other->gone || dist(c.x, c.y, other->x, other->y) >= 700.0) continue;
        const double share = double(o.health) / (std::max)(1, o.block.max_health);
        if (share < least) least = share, who = id;
    }
    f.cast.aid = who;
}

// The magician's cast of this decision: the aid for a friend first, else its spell.
bool CreatureSpells::mage_cast(Creature& c, CreatureFight& f) {
    const int spell = mage_spell(c);
    if (spell == 72 && boosted(c.id)) return true;
    if (aid(c, f)) return true;
    if (spell != 7 && spell != 2 && spell != 24) return cast_on_hero(c, f, spell);
    set_aid(c, f, spell);
    const Creature* other = c_.creature(f.cast.aid);
    if (!other) return false;
    start(c, f, spell, {other->x, other->y});
    return true;
}

// The mark 8: the cage from afar, a band of 350 to 600, a cast in one decision of three.
bool CreatureSpells::decide_mage(Creature& c, CreatureFight& f, double d, int reach) {
    const bool anducar = c.type == 182 || c.type == 183;
    if (!anducar && cage(c, f, d, 40)) return true;
    if (c.type == 216 && ready(f) && blink(c, f, reach)) return true;
    if (!c.moving() && band(c, f, d, {350.0, 600.0, 20})) return true;
    double x = 0, y = 0;
    if (!target_point(f, &x, &y)) return false;
    const bool sight = c_.sees_cell(c, unit_to_cell(x), unit_to_cell(y));
    const bool may = ready(f) || anducar || c.type == 144;
    const bool fought = c_.hero().target == c.id && c_.random().next() % 3 == 0;
    if (sight && may && (c_.random().next() % 3 == 1 || fought)) {
        return mage_cast(c, f);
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
        case CasterKind::IceDruid:
            return decide_druid(c, f, d, reach);
        case CasterKind::BlackMage:
            return decide_black(c, f, d);
        case CasterKind::Trapper:
            return decide_trapper(c, f);
        case CasterKind::Spider:
            return decide_spider(c, f, d, reach);
        case CasterKind::Flower:
            return decide_flower(c, f, d, reach);
        case CasterKind::IceChampion:
        case CasterKind::MiniMummy:
        case CasterKind::Dryad:
        case CasterKind::HellGolem:
        case CasterKind::Fetzer:
        case CasterKind::Queen:
            return decide_art(c, f, d, reach);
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
    // The spells strike the heroes alone; against a creature the casters fight hand to hand (the ally casts from
    // tend_allies).
    if (d > kCastRange || (f.target && !Combat::is_remote_hero_id(f.target))) return false;
    if (kind == CasterKind::None) return decide_archer(c, f, d, reach);
    if (f.cast.volley > 0) {
        --f.cast.volley;
        return throw_dagger(c, f);
    }
    if (f.cast.stand > 0) {
        if (c.moving()) return true;  // it stands once it is there
        --f.cast.stand;
        halt(c);
        return true;
    }
    switch (kind) {
        case CasterKind::Low:
            return decide_low(c, f, d, reach);
        case CasterKind::Mage:
            return decide_mage(c, f, d, reach);
        case CasterKind::Dragon:  // meteors beyond reach + 500, one of two, then 10 ticks standing; else the breath
            if (d > reach + 500.0 && c_.random().next() % 2 != 0 && cast_on_hero(c, f, 26)) {
                f.cast.stand = 10;
                return true;
            }
            return d >= 371.0 && c_.random().next() % 101 < 5 && cast_on_hero(c, f, kBreath);
        case CasterKind::BigDemon:
            return decide_demon(c, f, d, reach);
        default:
            return decide_special(c, f, d, reach);
    }
}

}  // namespace sacred::game
