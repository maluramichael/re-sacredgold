#include "rules/reward_runes.h"

#include "rules/types.h"

namespace sacred::rules {
namespace {

// The switch over the hero type in 0x45F410; both forms of the Vampiress share a list.
const std::vector<uint32_t> class_lists[] = {
    // Seraphim
    {5387, 5391, 5393, 5394, 5395, 5398, 5409, 5569, 5570, 5571, 5572, 5573, 5611, 5612, 5613, 5614},
    // Gladiator
    {5553, 5554, 5555, 5556, 5615, 5616, 5617, 5618, 5619, 5621, 5622, 5628},
    // Battle Mage
    {5375, 5376, 5377, 5378, 5379, 5381, 5383, 5385, 5392, 5397, 5399,
     5400, 5401, 5402, 5404, 5405, 5406, 5407, 5408, 5410, 5411},
    // Dark Elf
    {5417, 5565, 5566, 5567, 5568, 5576, 5577, 5578, 5579, 5580, 5581, 5582, 5583, 5584, 5585, 5586, 5587},
    // Wood Elf
    {5403, 5412, 5413, 5414, 5415, 5416, 5418, 5561, 5562, 5563, 5564, 5623, 5624, 5625, 5626, 5627},
    // Vampiress
    {5592, 5593, 5594, 5595, 5596, 5597, 5598, 5600, 5602, 5604, 5606, 5609, 5557, 5558, 5559, 5560},
    // Dwarf
    {5767, 5768, 5769, 5770, 5771, 5772, 5773, 5774, 5775, 5776, 5777, 5778, 5779, 5780, 5781, 5782},
    // Daemon
    {5634, 5635, 5636, 5637, 5638, 5639, 5640, 5641, 5642, 5643, 5644, 5645, 5646}};

}  // namespace

const std::vector<uint32_t>& reward_runes(int hero_class) {
    static const std::vector<uint32_t> none;
    static const int list_of[kDaemon + 1] = {-1, 0, 1, 2, 3, 4, 5, 5, 6, 7};
    if (hero_class < kSeraphim || hero_class > kDaemon) return none;
    return class_lists[list_of[hero_class]];
}

uint32_t reward_rune(const GameData& g, Random& r, int hero_class) {
    const std::vector<uint32_t>& list = reward_runes(hero_class);
    if (list.empty()) return 0;
    uint32_t type = 0;
    for (int draw = 0; draw < 6; ++draw) {
        type = list[size_t(r.below(int(list.size())))];
        const WeaponRecord* w = g.weapons.find(type);
        if (w && !(w->values.flags & 0x40) && type < g.items.size() && g.items[type].rune()) break;
    }
    return type;
}

}  // namespace sacred::rules
