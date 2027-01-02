#pragma once
// The name of a made item (0x5C3130): from its family, its quality, its element and its bonuses, as a key of
// global.res. docs/module-rules.md "The name of a made item".
#include <cstdint>

#include "rules/random.h"

namespace sacred {
struct GameData;
struct ItemValues;
}  // namespace sacred

namespace sacred::rules {

struct NamedItem {
    int category = 0;
    int family = 0;            // word 38 of its template, -1 where that has none
    const ItemValues& values;  // finished, with the quality
};
// The key with bit 31 set, as the items carry it; 0 leaves the item the name of its type.
uint32_t made_item_name(const GameData& g, Random& r, const NamedItem& item);

}  // namespace sacred::rules
