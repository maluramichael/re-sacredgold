#include "game/combat.h"

#include <algorithm>
#include <cmath>

#include "game/actors.h"
#include "game/arts.h"
#include "game/game.h"
#include "game/session.h"
#include "game/terrain.h"
#include "gamedata/gamedata.h"
#include "rules/arts.h"
#include "rules/item_rules.h"

namespace sacred::game {

void HeroArts::queue_set_fireball(uint32_t id) {
    // 0x53533D can trigger on its own missiles. Never append to the vector being flown.
    // ponytail: cap this cascade at 32 live or queued bolts, revisit if a native trace needs more.
    if (bolts_.size() + set_fireballs_.size() < 32) set_fireballs_.push_back(id);
}

void Combat::land_flyer(Creature& c, CreatureFight& f) {
    f.swoop = false;
    stand_down(c, f);
    const auto* cage = rules::known_spell(40);
    if (cage && random_.below(101) < hero_block().effects.cage)
        arts_->stun(c.id, 0.667 + rules::spell_value(*cage, 0, hero_level() / 3));
}

void Combat::split_target(const Creature& c, CreatureFight& f) {
    // 0x56F01B: the roll precedes the checks for large or protected victims.
    const float chance = hero_block().effects.split;
    if (f.split || chance <= 0 || random_.below(101) >= chance || (c.flags & 0x80200) || f.size >= 300) return;
    const Hero& h = s_.game().hero();
    const int start = int(std::atan2(-h.dir_y, h.dir_x) * 180.0 / 3.141592653589793);
    const int radius = reach_to(c.id);
    for (int angle = start; angle < start + 360; ++angle) {
        const double x = h.x + radius * std::cos(double(angle));
        const double y = h.y + radius * std::sin(double(angle));
        if (!s_.terrain().walkable(unit_to_cell(x), unit_to_cell(y), h.floor)) continue;
        f.split = true;
        f.health = f.health / 2 + 1;
        splits_.push_back({c.type, f.level, h.floor, f.health, x, y});
        break;
    }
}

// Adding the second body can invalidate every reference held by the current attack.
void Combat::finish_splits() {
    for (const Split& part : splits_) {
        Creature other;
        other.type = part.type;
        other.level = part.level;
        other.origin = Origin::Script;
        other.hostile = other.flags_set = true;
        other.flags = 1;
        other.x = other.home_x = part.x;
        other.y = other.home_y = part.y;
        other.floor = other.home_floor = part.floor;
        const auto* rec = data().creatures.find(uint32_t(part.type));
        if (!rec) continue;
        CreatureFight twin;
        twin.id = s_.population().add_creature(other).id;
        twin.level = part.level;
        twin.hostile = twin.attackable = twin.split = true;
        make_creature_block(other, *rec, twin);
        twin.health = part.health;
        constexpr bool kArmed = false;
        twin.size = type_size(part.type, kArmed);
        fights_.emplace(twin.id, twin);
    }
    splits_.clear();
}

namespace {

// 0x532E3C. The warrior changes type on each rise. The other five types can only rise once.
int rising_type(rules::Random& random, int type, int chance, bool spent) {
    switch (type) {
        case 32:
            if (random.below(101) >= chance) return 0;
            if (!random.below(3)) return 113;
            return random.below(3) ? 112 : 116;
        case 112:
            if (random.below(101) >= chance) return 0;
            return random.below(2) ? 114 : 117;
        case 113:
        case 116:
            return random.below(101) < chance ? type + 1 : 0;
        case 114:
        case 117:
            return random.below(101) < chance ? 115 : 0;
        case 48:
        case 80:
        case 81:
        case 142:
        case 143:
            return random.below(101) < chance && !spent ? type : 0;
        default:
            return 0;
    }
}

}  // namespace

bool Combat::undead_rises(Creature& c, CreatureFight& f, const rules::StrikeResult& hit, bool special) {
    if (f.block.creature_class != 5 || !remote_.empty()) return false;
    int chance = special ? 45 : 90;
    if (random_.roll(0, hit.damage) < hit.dealt[rules::kFire]) chance /= 2;
    if (random_.below(100) < rules::item_chance(balance_, 863, hero_block().effects.exorcism)) return false;
    const int next = rising_type(random_, c.type, chance, f.block.champion || f.block.boss || f.risen);
    if (!next || !data().creatures.find(uint32_t(next))) return false;
    f.risen = next == c.type;
    c.type = next;
    f.rising = true;
    f.phase = CreatureFight::Phase::Dying;
    f.phase_time = 0;
    f.health = 0;
    c.dead = true;
    c.way.clear();
    c.way_floor.clear();
    c.next = 0;
    c.stride = Stride::Stand;
    return true;
}

void HeroArts::wound(uint32_t id, int damage, double seconds) {
    if (damage < 10 || is_burning(id)) return;
    const int per_second = damage / 10;
    const float bleed[4] = {float(per_second), 0, 0, 0};
    add_dot(id, seconds, bleed);
}

bool Combat::terror(Creature& c, CreatureFight& f, int bronze) {
    const int limit = rules::terror_level(balance_, difficulty_, hero_block().effects.terror, hero_level());
    if (!limit || bronze > limit || f.block.champion || f.block.boss || !(c.flags & 1)) return false;
    const auto* rec = data().creatures.find(uint32_t(c.type));
    if (!rec || (rec->flags & CreatureRecord::kBig)) return false;
    if (random_.below(101) < hero_level() - f.level) drop_weapon(c, f);
    kill(c, f, Slayer::Hero);
    return true;
}

void Combat::strike_items(Creature& c, CreatureFight& f, rules::StrikeResult& hit, const rules::StrikeContext& ctx) {
    const auto& block = hero_block();
    const auto& e = block.effects;
    if (hit.stunned && f.health >= 2) arts_->stun(c.id, 0.5);
    const int maximum = hero_max_health();
    const float lost = float(maximum - hero_health()) / float(std::max(1, maximum));
    hit.damage = rules::rage_damage(balance_, e.rage, hit.damage, lost);
    if (!ctx.spell && block.critical > 0 && rules::roll_rare_effect(random_, rules::critical_chance(block.critical)))
        hit.damage = rules::critical_damage(random_, hit.damage);
    split_target(c, f);
    // 0x56F679 chooses the pile by successive coins before rolling its amount.
    if (e.gold > 0 && random_.below(101) < e.gold) {
        rules::DropItem pile;
        pile.kind = rules::DropItem::Gold;
        pile.type = 5132;
        while (pile.type < 5135 && !random_.below(2)) ++pile.type;
        pile.gold = std::min({rules::gold_amount(balance_, random_, f.level), hit.damage, f.health});
        lay_down(c, pile);
    }
    const int spent = rules::life_spent(balance_, e.sacrifice, hit.damage);
    if (spent > 0) {
        hit.damage += spent;
        set_hero_health(std::max(1, hero_health() - spent));
    }
    if (!ctx.periodic && e.leech > 0) {
        const int taken = std::min(hit.damage, f.health);
        set_hero_health(hero_health() + rules::life_returned(balance_, difficulty_, e.leech, {taken, ctx.distance}));
    }
}

}  // namespace sacred::game
