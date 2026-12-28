// The Gladiator's Throwing Blades 1013 (0x4FF0B0, docs/combat/kampfkuenste.md "The thrown weapon"): the weapon itself
// leaves the hand, flies past the target as a ground item (0x44DED0, 0x44DFE0), strikes the first foe it touches and
// stays where it is until the hero picks it up.
#include <algorithm>
#include <cmath>

#include "game/actors.h"
#include "game/arts.h"
#include "game/combat.h"
#include "game/coords.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "gamedata/weapons.h"
#include "rules/arts.h"
#include "rules/item_rules.h"

namespace sacred::game {
namespace {

constexpr double kSecondsPerUnit = 0.001;  // 0x501F97: distance to the target * 0.1 * 0.01
constexpr double kPastTarget = 200.0;      // 0x501DD8: as far behind the target as it stands away, and this
constexpr double kArcHeight = 80.0;        // 0x501F8F (a creature's throw: 55)
constexpr int kSamples = 6;                // 0x44E3F0: points between the start and where it is now
constexpr double kSpin = 20.0;             // assumption: turns about the upright while it flies

// The type keeps a flight that outlived a loaded game off a stranger with the same number.
WorldObject* object_of(Population& p, uint32_t id, int32_t type) {
    auto& all = p.objects();
    const auto it = std::find_if(all.rbegin(), all.rend(), [id](const WorldObject& o) { return o.id == id; });
    return it != all.rend() && !it->gone && it->type == type ? &*it : nullptr;
}

void place(WorldObject& o, double x, double y, double lift) {
    o.px = x;
    o.py = y;
    o.cx = unit_to_cell(x);
    o.cy = unit_to_cell(y);
    o.x = cell_center_units(o.cx);
    o.y = cell_center_units(o.cy);
    o.lift = lift;
}

}  // namespace

// The damage of the thrown thing alone (0x56BC1A, 0x56ACD0): its own values, its flat bonuses 801..804 and its weapon
// percentages 805..808; nothing of the hero's strength or skills.
// ponytail: a bonus that grows with an attribute counts with its plain value, as no weapon carries one so far seen.
void thrown_damage(rules::CombatBlock& b, const ItemValues& v) {
    for (int k = 0; k < rules::kDamageKinds; ++k) {
        b.damage_min[k] = float(v.damage_min[k]);
        b.damage_max[k] = float(v.damage_max[k]);
        b.damage_factor[k] = 1.0f;
    }
    for (int s = 0; s < 8; ++s) {
        const int effect = int(v.bonus_effect[s] & 0xffff), kind = (effect - 801) % 4;
        const int cond = v.bonus_condition[s], enemy = cond & 0xff, hero = (cond >> 8) & 0xf;
        // Only bonuses against everybody, for every class or the Gladiator's (0x568B30).
        if ((enemy != 0 && enemy != 13) || (hero != 0 && hero < 7 && hero != rules::kGladiator)) continue;
        if (effect >= 801 && effect <= 804 && !(cond & 0x8000)) {
            b.damage_min[kind] += float(v.bonus_value[s]);
            b.damage_max[kind] += float(v.bonus_value[s]);
        } else if (effect >= 805 && effect <= 808 && (cond & 0x4000)) {
            b.damage_factor[kind] *= 1.0f + float(v.bonus_value[s]) / 100.0f;
        }
    }
}

// The left hand goes first (0x501D39). The original takes whatever it holds there; a shield stays in the arm here.
int HeroArts::throw_slot() const {
    const HeroInventory& inv = hero().inventory();
    for (const int slot : {int(rules::kLeftHand), int(rules::kRightHand)}) {
        const InventoryItem* it = inv.item(inv.equipped(slot));
        if (it && it->category == rules::cat::Weapon) return slot;
    }
    return -1;
}

void HeroArts::throw_weapon(float factor) {
    const int slot = throw_slot();
    if (slot < 0 || flying_.object) return;
    const Action& a = action_;
    const Hero& h = s_.game().hero();
    const Creature* t = a.target && alive(a.target) ? c_.creature(a.target) : nullptr;
    const double tx = t ? t->x : a.px, ty = t ? t->y : a.py;
    const double d = (std::max)(1.0, std::hypot(tx - h.x, ty - h.y));

    Flight1013 f;
    f.floor = h.floor;
    f.level = a.level;
    f.factor = factor;
    f.block = hero().block();
    f.x0 = h.x;
    f.y0 = h.y;
    f.x1 = tx + (tx - h.x) / d * (d + kPastTarget);
    f.y1 = ty + (ty - h.y) / d * (d + kPastTarget);
    f.len = d * kSecondsPerUnit;
    if (const auto at = weapon_point(slot == rules::kLeftHand)) {
        f.x0 = at->x;
        f.y0 = at->y;
    }

    ThrownWeapon w;
    hero().inventory().remove(hero().inventory().equipped(slot), &w.item);
    f.type = int32_t(w.item.type);
    thrown_damage(f.block, w.item.values);

    WorldObject o;
    o.type = f.type;
    o.origin = Origin::Script;
    o.has_point = true;
    o.floor = f.floor;
    o.heading = double(s_.types().get(o.type).angle);
    o.lying = true;
    place(o, f.x0, f.y0, 0);
    f.object = s_.population().add_object(o).id;
    // Listed at the hero's feet until it lands: a game saved in the air keeps the weapon.
    w.object = f.object;
    w.x = h.x;
    w.y = h.y;
    w.floor = f.floor;
    thrown_.push_back(w);
    flying_ = f;
}

void HeroArts::tick_throw(double dt) {
    if (!flying_.object) return;
    WorldObject* o = object_of(s_.population(), flying_.object, flying_.type);
    if (!o) {  // picked up in the air
        flying_ = Flight1013();
        return;
    }
    flying_.t += dt;
    if (flying_.t >= flying_.len) {
        land_throw(flying_.x1, flying_.y1);
        return;
    }
    const double now = flying_.t / flying_.len;
    o->tilt.z = float(flying_.t * kSpin);
    for (int k = 0; k < kSamples; ++k) {
        const double s = now * (1.0 / 15.0 + 0.2 * k);
        const double x = flying_.x0 + (flying_.x1 - flying_.x0) * s, y = flying_.y0 + (flying_.y1 - flying_.y0) * s;
        place(*o, x, y, kArcHeight * (1.0 - 4.0 * (s - 0.5) * (s - 0.5)));
        const auto found = foes_within(x, y, double(s_.types().get(flying_.type).hit_size), FoeReach::Body);
        if (found.empty()) continue;
        thrown_strike(found.front());
        land_throw(x, y);
        return;
    }
}

// A weapon art's strike (attack (1,3 + 0,125 L), damage times the art's factor) with the thrown weapon's damage and
// without the halving of two weapons.
void HeroArts::thrown_strike(uint32_t id) {
    Creature* t = c_.creature(id);
    if (!t) return;
    rules::StrikeContext ctx;
    ctx.difficulty = c_.difficulty();
    ctx.attacker_player = true;
    ctx.attacker_weapon = true;
    ctx.event_factor = flying_.factor;
    ctx.attack_factor = rules::weapon_art_attack_factor(flying_.level);
    const double tx = t->x, ty = t->y;
    const int tfloor = t->floor;
    c_.thrown_block_ = &flying_.block;
    c_.hero_land_hit(*t, &ctx);
    c_.thrown_block_ = nullptr;
    ++strikes_;
    fx(ArtFx::Role::Hit, tx, ty, tfloor, 0, 0xffffffffu, 1013);
}

// It stays where it is (0x44E45x, 0x44E742). Over ground nobody can stand on it falls back along its way: the original
// leaves it there, here it would be lost.
void HeroArts::land_throw(double x, double y) {
    if (!flying_.object) return;
    const Flight1013 f = flying_;
    flying_ = Flight1013();
    WorldObject* o = object_of(s_.population(), f.object, f.type);
    if (!o) return;
    const Hero& h = s_.game().hero();
    double px = x, py = y;
    for (int i = 1; i <= 20 && !s_.terrain().walkable(unit_to_cell(px), unit_to_cell(py), f.floor); ++i) {
        px = x + (h.x - x) * i / 20.0;
        py = y + (h.y - y) * i / 20.0;
    }
    place(*o, px, py, 0);
    o->tilt = Vec3{};
    ThrownWeapon w;
    w.object = f.object;
    w.x = px;
    w.y = py;
    w.floor = f.floor;
    w.landed = true;
    thrown_.push_back(w);
}

std::vector<ThrownWeapon> HeroArts::take_thrown() {
    std::vector<ThrownWeapon> out;
    out.swap(thrown_);
    return out;
}

}  // namespace sacred::game
