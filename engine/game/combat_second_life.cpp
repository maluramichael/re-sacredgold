// The undead that rise again (docs/module-combat.md): the first death of some types is no kill yet.
#include "game/actors.h"
#include "game/combat.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "rules/second_life.h"

namespace sacred::game {

namespace {

constexpr double kLiesBeforeRising = 4.0;  // seconds from the death (0x541EA7)

}  // namespace

rules::LastBlow Combat::blow_of(const rules::StrikeResult& strike) const {
    rules::LastBlow b;
    b.difficulty = difficulty_;
    b.fire = int(strike.dealt[rules::kFire]);
    b.damage = strike.damage;
    return b;
}

rules::LastBlow Combat::hero_blow(const rules::StrikeResult& strike, bool art) const {
    rules::LastBlow b = blow_of(strike);
    b.art = art;
    b.exorcism = rules::item_chance(balance_, 863, hero_block().effects.exorcism);
    const auto& sets = s_.character().set_counts();
    const auto pieces = [&sets](int set) {
        const auto it = sets.find(set);
        return it == sets.end() ? 0 : it->second;
    };
    b.purple_potion = s_.character().potions().against_undead > 0;
    b.set1 = pieces(1);
    b.set18 = pieces(18);
    return b;
}

// True: c, perhaps in its next body, will stand up. In a network game every death is final (0x532DE1).
bool Combat::falls_to_rise(Creature& c, CreatureFight& f, const rules::LastBlow& blow) {
    if (f.block.creature_class != rules::kUndeadClass || !remote_.empty()) return false;
    const int32_t next = rules::roll_next_body(random_, c.type, blow);
    if (next == 0 || !s_.data().creatures.find(uint32_t(next))) return false;
    const bool spent = f.second_life == SecondLife::Used || f.block.champion || f.block.boss;
    if (next == c.type && spent) return false;  // bit 0x200 of +0x1F4, looked at after the roll
    c.type = next;
    f.second_life = SecondLife::Pending;
    return true;
}

void Combat::rise_when_due(Creature& c, CreatureFight& f) {
    if (f.phase_time <= kLiesBeforeRising) return;
    f.health = rules::second_life_health(random_, f.block.max_health);
    rise(c, f);
}

}  // namespace sacred::game
