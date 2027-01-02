// The weapon arts of the creatures (docs/combat/creature-spells.md "The weapon arts"): the ice elf champion, the mini
// mummies, the dryads, the hell golems, the Fetzers and the queens decide here (0x4D4E50, the marks 0x20A to 0x21C),
// and here are the strikes, leaps, throws and arrows of these arts and of the flowers' leap.
#include <algorithm>
#include <cmath>
#include <iterator>

#include "game/actors.h"
#include "game/arts.h"
#include "game/creature_spells.h"
#include "game/game.h"
#include "game/path.h"
#include "game/session.h"
#include "game/terrain.h"
#include "gamedata/gamedata.h"
#include "model/outfit.h"
#include "rules/arts.h"
#include "rules/character.h"
#include "rules/combat.h"
#include "rules/item_rules.h"
#include "rules/loot.h"

namespace sacred::game {
namespace {

constexpr double kRadians = 3.14159265358979323846 / 180.0;
constexpr double kFlurryReach = 45.0;  // 0x5038F0: a strike of an art lands up to the reach and this
constexpr double kArrowSpeed = 600.0, kArrowLife = 1.5, kHomingSpeed = 400.0;
constexpr double kArrowRange = kArrowSpeed * kArrowLife;
constexpr double kThrowGap = 0.7;  // seconds from throw to throw of a volley
constexpr int kDaggerClass = 5;
constexpr uint32_t kDagger = 1712, kBows[] = {1732, 1733};  // 0x6B0; 0x4D4A80: 0x6C4 or 0x6C5

double first_point(const MotionTiming& m) {
    return m.n_points > 0 ? m.points[0] : m.hit > 0 ? m.hit : 0.5;
}

// Speed of a leap's clip by its width: the Dark Elf's 1043 (0x509FF5), the Wood Elf's 1003.
double leap_rate(int art, double width) {
    if (width < 10.0) return 5.0;
    if (width > 500.0) return 1.0;
    return art == 1043 ? 6.0 - 0.0101 * width : (std::max)(1.0, 5.0 - std::floor(width / 99.0));
}

// The slot an art plays: the mini mummies and the hell golems have their own for 1059, the bow's arts and whoever has
// none for his weapon play an attack.
int art_slot(int art, CasterKind kind, int weapon_class, uint32_t roll) {
    if (art == 1059 && kind == CasterKind::MiniMummy) return roll % 3 == 0 ? 144 : 145 + int(roll / 3 % 2);
    if (art == 1059 && kind == CasterKind::HellGolem) return roll % 2 != 0 ? kPlainClip : weapon_class == 2 ? 212 : 211;
    if (art == 1004 || art == 1008 || art == kBowShot) return kPlainClip;
    const int slot = weapon_art_slot(art, weapon_class);
    return slot ? slot : kPlainClip;
}

}  // namespace

bool creature_art(int spell) {
    switch (spell) {
        case 1003:
        case 1004:
        case 1008:
        case 1013:
        case 1043:
        case 1059:
        case 1062:
        case 1066:
        case 1067:
        case kBowShot:
            return true;
        default:
            return false;
    }
}

int art_chance(int base, rules::Difficulty d) {
    static constexpr int kPercent[rules::kDifficulties] = {20, 60, 80, 100, 130};
    return base * kPercent[size_t(d)] / 100;
}

CreatureSpells::CastClip CreatureSpells::art_clip(const Creature& c, const CreatureFight& f, int spell, SpellAim at) {
    const auto slot_motion = [&](int slot) { return c_.timing(c.type, FightMotion::Slot, 0, slot); };
    const double width = casting::dist(c.x, c.y, at.x, at.y);
    if (spell == 1043) return {144, slot_motion(144), leap_rate(spell, width), 0.3};
    if (spell == 1003) return {84, slot_motion(84), leap_rate(spell, width), 0.25};
    CastClip clip;
    if (spell == 1013) {
        clip.slot = 147;
        clip.motion = slot_motion(clip.slot);
        clip.motion.duration = (std::min)(clip.motion.duration, kThrowGap);
        return clip;
    }
    const int weapon = c_.creature_weapon_class(c);
    clip.slot = art_slot(spell, caster_kind(c.type), weapon, uint32_t(c_.random().next()));
    clip.motion = clip.slot == kPlainClip ? c_.timing(c.type, FightMotion::Attack, weapon, 0) : slot_motion(clip.slot);
    clip.rate = rules::attack_clip_rate(c_.balance(), f.block.attack_speed, 1.0f,
                                        clip.motion.speed > 0 ? clip.motion.speed : 1.0f);
    if (clip.rate <= 0.01) clip.rate = 1.0;
    clip.act = first_point(clip.motion);
    return clip;
}

// ---- who and when -------------------------------------------------------------------------------------------------

bool CreatureSpells::sees_target(const Creature& c, const CreatureFight& f) const {
    double x = 0, y = 0;
    return target_point(f, &x, &y) && c_.sees_cell(c, unit_to_cell(x), unit_to_cell(y));
}

// An ordered art of the hands waits until its maker has come up like for a strike.
bool CreatureSpells::come_up(Creature& c, CreatureFight& f, double d, int reach) {
    if (d > reach + 15.0 || !sees_target(c, f) || !cast_on_hero(c, f, f.cast.wanted)) return false;
    if (caster_kind(c.type) != CasterKind::IceChampion) f.cast.stand = 10;
    return true;
}

// Mark 0x20A (0x4D8133): in one decision of three within the reach and 30, by a coin 1067 or 1066.
int CreatureSpells::champion_art(double d, int reach) {
    if (d >= reach + 30.0 || c_.random().next() % 3 != 0) return 0;
    return c_.random().next() % 2 == 0 ? 1067 : 1066;
}

// The marks 0x217 (0x4DA90D), 0x21B (0x4DA9EC) and 0x21C (0x4DAA8A). A Fetzer starts at 0x21A (0x4D9A62): beside
// another one who fights the hero he turns careful in one case of three, else bold.
int CreatureSpells::rolled_art(const Creature& c, CreatureFight& f) {
    const CasterKind kind = caster_kind(c.type);
    if (kind == CasterKind::Fetzer && f.cast.mark == kUnmarked) {
        const bool beside =
            c_.remote_.empty() && std::any_of(c_.fights_.begin(), c_.fights_.end(), [&](const auto& other) {
                const Creature* o = other.first != c.id && casting::fights(other.second) && !other.second.target
                                        ? c_.creature(other.first)
                                        : nullptr;
                return o && caster_kind(o->type) == CasterKind::Fetzer;
            });
        f.cast.mark = beside && c_.random().next() % 3 == 0 ? kCareful : kBold;
    }
    const bool rare = kind == CasterKind::HellGolem || f.cast.mark == kCareful;
    const int base = rare ? 15 : c.type == 344 ? 30 : 50;
    if (art_chance(base, c_.difficulty()) <= c_.random().next() % 100 + 1) return 0;
    return kind == CasterKind::HellGolem ? 1059 : 1067;
}

bool CreatureSpells::decide_art(Creature& c, CreatureFight& f, double d, int reach) {
    if (f.cast.wanted) return come_up(c, f, d, reach);
    switch (caster_kind(c.type)) {
        case CasterKind::MiniMummy:
            return decide_mummy(c, f, d, reach);
        case CasterKind::Dryad:
            return decide_dryad(c, f, d, reach);
        case CasterKind::IceChampion:
            f.cast.wanted = champion_art(d, reach);
            break;
        default:
            f.cast.wanted = rolled_art(c, f);
            break;
    }
    return f.cast.wanted && come_up(c, f, d, reach);
}

// Mark 0x20D (0x4D8C4F): while two of its group strike it runs about the hero, else 1059 by the roll.
bool CreatureSpells::decide_mummy(Creature& c, CreatureFight& f, double d, int reach) {
    if (f.block.boss || f.block.champion || c.type == 363) return decide_mummy_leader(c, f, d, reach);
    const auto striking = std::count_if(c_.fights_.begin(), c_.fights_.end(), [&](const auto& other) {
        if (other.first == c.id || other.second.phase != CreatureFight::Phase::Strike) return false;
        const Creature* o = c_.creature(other.first);
        return o && c.group != 0 && o->group == c.group;
    });
    if (striking >= 2) return run_about(c, f, std::floor(1.5 * reach), 15);
    if (art_chance(40, c_.difficulty()) <= c_.random().next() % 100 + 1) return false;
    f.cast.wanted = 1059;
    f.cast.ready = now_ + 2.0;
    return come_up(c, f, d, reach);
}

// The leaders of the mini mummies (0x4D8F49): too near they blink to three reaches from the hero; else by a coin, once
// their deadline passed, they take a dagger and then throw 3 to 5 of them; else they run about at three reaches.
bool CreatureSpells::decide_mummy_leader(Creature& c, CreatureFight& f, double d, int reach) {
    double x = 0, y = 0;
    if (!target_point(f, &x, &y)) return false;
    if (d < std::floor(1.5 * reach)) {
        const double a = double(c_.random().next() % 361) * kRadians;
        const double px = x + std::cos(a) * 3.0 * reach, py = y + std::sin(a) * 3.0 * reach;
        if (!s_.terrain().walkable(unit_to_cell(px), unit_to_cell(py), c.floor)) return false;
        teleport(c, px, py);
        casting::face(c, x, y);
        f.cast.ready = now_ + 2.0;
        return true;
    }
    if ((ready(f) || c.type == 363) && c_.random().next() % 2 == 0) {
        f.cast.ready = now_ + 2.0;
        if (c_.creature_weapon_class(c) != kDaggerClass) {
            hand_over(c, kDagger);
            return true;
        }
        f.cast.volley = 2 + c_.random().next() % 3;
        return throw_dagger(c, f);
    }
    return c.moving() || run_about(c, f, 3.0 * reach, 15);
}

bool CreatureSpells::throw_dagger(Creature& c, CreatureFight& f) {
    if (!cast_on_hero(c, f, 1013)) return false;
    f.cast.stand = 10;
    return true;
}

// Mark 0x20E (0x4D8657): too near, in one decision of three she leaps out of sight and shoots from there (mark 0x210,
// 0x4D8980); from farther off, in one of six, an art of the bow.
bool CreatureSpells::decide_dryad(Creature& c, CreatureFight& f, double d, int reach) {
    const bool landed = f.cast.mark == kLanded;
    if (d < 2.0 * reach) {
        f.cast.mark = kUnmarked;
        return !landed && c_.random().next() % 3 == 0 && leap_away(c, f);
    }
    if (d > kArrowRange || !sees_target(c, f)) return false;
    if (!landed && c_.random().next() % 6 == 1) {
        const int art = c_.random().next() % 3 == 0 ? 1062 : c_.random().next() % 2 == 0 ? 1004 : 1008;
        if (!cast_on_hero(c, f, art)) return false;
        f.cast.stand = 5;
        return true;
    }
    const bool bow = c_.creature_weapon_class(c) == 7;
    if (landed && !bow) take_bow(c);
    if (landed || bow) return cast_on_hero(c, f, kBowShot);
    double x = 0, y = 0;
    casting::halt(c);
    if (target_point(f, &x, &y)) casting::face(c, x, y);
    return true;
}

// A place 300 to 500 off that she cannot walk to straight, but from where a way leads to the hero.
// Steps of 0.1 rad and at most 8 searches, the original turns by 0.01 rad.
bool CreatureSpells::leap_away(Creature& c, CreatureFight& f) {
    double hx = 0, hy = 0;
    if (!target_point(f, &hx, &hy)) return false;
    const CellPos from{c.cell_x(), c.cell_y(), c.floor}, hero{unit_to_cell(hx), unit_to_cell(hy), -1};
    const double first = double(c_.random().next() % 629) * 0.01;
    for (int i = 0, searches = 0; i < 63 && searches < 8; ++i) {
        const double a = first + 0.1 * i, r = 300.0 + double(c_.random().next() % 201);
        const double x = c.x + std::cos(a) * r, y = c.y + std::sin(a) * r;
        const CellPos to{unit_to_cell(x), unit_to_cell(y), c.floor};
        if (!s_.terrain().walkable(to.x, to.y, to.floor) || straight_line(s_.terrain(), from, to, nullptr)) continue;
        ++searches;
        const Path way = find_path(s_.terrain(), to, hero);
        if (!way.found || way.partial) continue;
        start(c, f, 1003, {x, y});
        return true;
    }
    return false;
}

// 1043: at the hero, but no farther than the art carries.
bool CreatureSpells::leap_at_hero(Creature& c, CreatureFight& f) {
    double x = 0, y = 0;
    const rules::WeaponArtRecord* w = rules::known_weapon_art(1043);
    if (!w || !target_point(f, &x, &y)) return false;
    const int level = rules::npc_art_level(c_.balance(), f.level, f.block.boss, f.block.champion);
    const double d = casting::dist(c.x, c.y, x, y);
    const double share = (std::min)(1.0, double(rules::weapon_art_damage_factor(*w, level)) / (std::max)(1.0, d));
    x = c.x + (x - c.x) * share;
    y = c.y + (y - c.y) * share;
    if (!s_.terrain().walkable(unit_to_cell(x), unit_to_cell(y), c.floor)) return false;
    start(c, f, 1043, {x, y});
    return true;
}

// The new weapon takes the place of what it held.
void CreatureSpells::hand_over(Creature& c, uint32_t weapon) {
    const auto held = [&](int32_t t) { return t > 0 && c_.holds_weapon(uint32_t(t)); };
    c.equipment.erase(std::remove_if(c.equipment.begin(), c.equipment.end(), held), c.equipment.end());
    c.equipment.push_back(int32_t(weapon));
    c_.refresh_block(c.id);
}

void CreatureSpells::take_bow(Creature& c) {
    hand_over(c, kBows[c_.random().next() % 2]);
}

// ---- what they do -------------------------------------------------------------------------------------------------

// 1059, 1066 and 1067: a strike at every hit point of the clip (1066 at the first alone) while the hero is in reach,
// else the art ends (0x4FF80A).
void CreatureSpells::blow(const Creature& c, CreatureFight& f) {
    const rules::WeaponArtRecord* w = rules::known_weapon_art(f.cast.spell);
    double x = 0, y = 0;
    int floor = 0;
    const Combat::RemoteHero* r = f.target ? c_.remote_hero(uint8_t(f.target - Combat::kRemoteHeroBase)) : nullptr;
    const int reach = r ? c_.reach_to_remote(c, *r) : c_.reach_to(c.id);
    if (!w || !hero_point(f.target, &x, &y, &floor) || casting::dist(c.x, c.y, x, y) > reach + kFlurryReach) {
        f.strike_len = f.phase_time;
        return;
    }
    const GameData& g = s_.data();
    const OutfitSlots hands = creature_hands(g.items, g.weapons, c.equipment);
    const int weapon = c_.creature_weapon_class(c);
    const bool halved =
        weapon == 8 || (c_.holds_weapon(hands[rules::kRightHand]) && c_.holds_weapon(hands[rules::kLeftHand]));
    const int level = rules::npc_art_level(c_.balance(), f.level, f.block.boss, f.block.champion);
    Missile m;
    m.caster = c.id;
    m.spell = f.cast.spell;
    m.level = f.level;
    m.factor = rules::weapon_art_damage_factor(*w, level) * (halved ? 0.5f : 1.0f);
    m.attack = rules::weapon_art_attack_factor(level);
    // The next strike first: this one may end the fight.
    const MotionTiming clip = f.cast.slot == kPlainClip ? c_.timing(c.type, FightMotion::Attack, weapon, 0)
                                                        : c_.timing(c.type, FightMotion::Slot, 0, f.cast.slot);
    if (++f.cast.blows < clip.n_points && f.cast.spell != 1066) {
        f.hit_at = double(clip.points[f.cast.blows]) * f.strike_len;
        f.hit_done = false;
    }
    c_.emit(CombatEvent::Kind::Woosh, c.id, f.target, 0, x, y, floor, uint32_t(c_.weapon_woosh_profile(weapon)), 5);
    strike(m, f.target);
}

void CreatureSpells::release_weapon_art(const CreatureCast& cast, const Creature& c, Missile m) {
    if (cast.spell == 1003 || cast.spell == 1043) {
        leap(cast, c);
        return;
    }
    const rules::WeaponArtRecord* w = rules::known_weapon_art(cast.spell);
    const int level = cast.level;
    if (w) {
        m.factor = rules::weapon_art_damage_factor(*w, level);
        m.attack = rules::weapon_art_attack_factor(level);
    }
    const double aim = std::atan2(cast.y - c.y, cast.x - c.x);
    switch (cast.spell) {
        case 1013: {  // 750 units in the time the hero is far, a thousandth of a second a unit
            // Not faster than 40 units a picture, or a near throw would fly through him.
            const double seconds = (std::max)(1.0, casting::dist(cast.x, cast.y, c.x, c.y)) * 0.001;
            const double speed = (std::min)(750.0 / seconds, 2400.0);
            if (!cast.harmless) {
                const rules::DifficultyRules dr = rules::difficulty_rules(c_.balance(), c_.difficulty());
                const int item = rules::bronze_level(m.level, dr.off_level_proz, dr.base_off_level);
                rules::CombatBlock thing;
                thrown_damage(thing, rules::make_item(c_.loot_, c_.random(), kDagger, item, c_.difficulty(), 0).values);
                std::copy_n(std::begin(thing.damage_min), 4, std::begin(m.thing_low));
                std::copy_n(std::begin(thing.damage_max), 4, std::begin(m.thing_high));
            }
            fly(m, {aim, speed, 750.0 / speed, 10.0});
            break;
        }
        case 1008:  // homes on the hero and flies on through him
            if (!w) return;
            m.factor = float(w->b_base + w->b_step * float(level));
            m.rehit = 0.5;
            m.turn = 3.0;
            fly(m, {aim, kHomingSpeed, w->factor_base + double(w->factor_step) * level, 10.0});
            break;
        case 1004:
        case 1062:
            fly(m, {aim, kArrowSpeed, kArrowLife, 10.0});
            break;
        case kBowShot:  // with the sound of the weapon (0x4DF047)
            c_.emit(CombatEvent::Kind::Woosh, c.id, 0, 0, c.x, c.y, c.floor, c_.creature_weapon_profile(c), 3);
            fly(m, {aim, kArrowSpeed, kArrowLife, 10.0});
            break;
        default:  // the strikes of the hands (blow)
            break;
    }
}

// The leap of the flowers lasts half their clip (0x509E7B), the dryads' a quarter.
void CreatureSpells::leap(const CreatureCast& cast, const Creature& c) {
    const CreatureFight* f = c_.fight(c.id);
    if (!f) return;
    const double part = cast.spell == 1043 ? 0.5 : 0.25;
    const double seconds = part * art_clip(c, *f, cast.spell, {cast.x, cast.y}).length();
    leaps_.push_back({c.id, c.x, c.y, cast.x, cast.y, now_, now_ + seconds, cast.harmless});
}

void CreatureSpells::tick_leaps() {
    for (Leap& l : leaps_) {
        Creature* c = c_.creature(l.id);
        const auto it = c_.fights_.find(l.id);
        if (!c || c->dead || it == c_.fights_.end()) {
            if (c) c->lift = 0;
            l.until = 0;
            continue;
        }
        const double s = l.until > l.start ? std::clamp((now_ - l.start) / (l.until - l.start), 0.0, 1.0) : 1.0;
        if (!l.harmless) {
            c->x = l.x0 + (l.x1 - l.x0) * s;
            c->y = l.y0 + (l.y1 - l.y0) * s;
        }
        c->lift = casting::dist(l.x0, l.y0, l.x1, l.y1) / 12.0 * 4.0 * s * (1.0 - s);
        if (s >= 1.0 && caster_kind(c->type) == CasterKind::Dryad) it->second.cast.mark = kLanded;  // 0x50B70E
    }
    leaps_.erase(std::remove_if(leaps_.begin(), leaps_.end(), [&](const Leap& l) { return now_ >= l.until; }),
                 leaps_.end());
}

}  // namespace sacred::game
