#pragma once
// The runes a quest reward can be, one list per hero class (0x45F410).
#include <cstdint>
#include <vector>

#include "gamedata/gamedata.h"
#include "rules/random.h"

namespace sacred::rules {

const std::vector<uint32_t>& reward_runes(int hero_class);

// A rune from the list of the class, 0 for a class the game does not have. A draw that names no art or whose weapon
// record carries flag 0x40 is repeated up to five times.
uint32_t reward_rune(const GameData& g, Random& r, int hero_class);

}  // namespace sacred::rules
