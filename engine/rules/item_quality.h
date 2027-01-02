#pragma once
// The quality of a made item (0x42BF40, 0x5D2E40): the maker's key asks for a quality, the pass adds bonuses until the
// item is worth it. Rolls the sockets too, which count towards the quality. docs/module-rules.md "The quality pass".
#include <cstdint>
#include <vector>

#include "gamedata/bin_tables.h"
#include "rules/balance.h"
#include "rules/random.h"
#include "rules/types.h"

namespace sacred {
struct ItemValues;
}

namespace sacred::rules {

// What the pass has to know about the type of the item.
struct QualityItem {
    int category = 0;
    int weapon_kind = 0;
    int key = 0;  // the quality asked for, 0 to 15: see wanted_quality
    Difficulty difficulty = Difficulty::Bronze;
    bool merchant = false;
};

// The quality a key of the maker asks for (Balance.bin, table 3): 0 to 7 stay, 8 to 15 give 9, 11, 13, 15, 18, 21,
// 25, 25.
int wanted_quality(const Balance& b, int key);

// What the quality pass calls the kind of an effect (0x5D2D70).
enum class BonusKind : uint8_t {
    Damage = 0,      // 801 to 804, scaled by an attribute, and every effect without a kind of its own
    Multiplier = 1,  // 805 to 808
    AttackDefense = 2,
    Speed = 3,
    Regeneration = 4,
    Attribute = 5,
    Art = 6,
    Skill = 7,
    Special = 8  // 840 to 869
};
BonusKind bonus_kind(uint32_t effect);

// v holds the values of the item up to its magic bonus, its own level and its classes. Writes sockets, bonuses and the
// quality (bits 16 to 19 of the flags). Key 0 leaves the magic bonus alone, and a ring or an amulet none.
void roll_quality(const Balance& b, Random& r, const QualityItem& item, ItemValues& v);

}  // namespace sacred::rules
