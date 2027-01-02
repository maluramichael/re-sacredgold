#pragma once
// The name of a made item (0x5C3130): from its family, its quality, its element and its bonuses, as a key of
// global.res. docs/module-rules.md "The name of a made item".
#include <cstdint>

#include "rules/balance.h"
#include "rules/random.h"

namespace sacred {
struct GameData;
struct ItemValues;
}  // namespace sacred

namespace sacred::rules {

// The key with bit 31 set, as the items carry it; 0 leaves the item the name of its type. family is word 38 of its
// template, -1 where it has none, v the finished values with their quality.
uint32_t made_item_name(const GameData& g, const Balance& b, Random& r, int category, int family, const ItemValues& v);

}  // namespace sacred::rules
