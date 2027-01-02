#pragma once
// The magic bonus of a made item (0x5D4CE0) and the 34 lists it can draw its effect from (0x5E2310, 0x5E3800). The
// lists are compiled into the original; wpmod.bin only names their numbers. docs/module-rules.md "The bonus lists".
#include <cstdint>
#include <vector>

#include "rules/balance.h"
#include "rules/random.h"
#include "rules/types.h"

namespace sacred {
struct ItemValues;
struct WeaponModTemplate;
}  // namespace sacred

namespace sacred::rules {

// The effects of list 1..34: skills (600 + skill) in 1..13, combat arts and spells in 14..34. Empty for another number.
const std::vector<uint32_t>& bonus_list(uint32_t number);

// The hero type a combat art or spell belongs to (0x52DBA0), 0 for none or several.
int art_hero_type(uint32_t effect);

// An item that every class may use names the hero type of an art in the condition of the bonus.
uint16_t art_condition(const ItemValues& v, uint32_t effect);

struct MagicRoll {
    const WeaponModTemplate& item_template;
    int level = 1;
    Difficulty difficulty = Difficulty::Bronze;
};
// Rolls the entries of the template in order; the first that hits fills the first free slot.
void roll_magic_bonus(const Balance& b, Random& r, const MagicRoll& item, ItemValues& v);

}  // namespace sacred::rules
