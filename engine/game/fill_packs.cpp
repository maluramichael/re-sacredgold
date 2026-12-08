#include "game/fill_packs.h"

#include <initializer_list>

namespace sacred::game {
namespace {

bool one_of(int32_t type, std::initializer_list<int32_t> list) {
    for (const int32_t t : list)
        if (t == type) return true;
    return false;
}

}  // namespace

int pack_slots(PackCounters& counters, int32_t type, int creature_class, const std::function<int32_t()>& rand,
               bool dungeon) {
    int slots = 0;
    const auto draw = [&rand, dungeon](int base, int spread) { return (base + rand() % spread) / (dungeon ? 2 : 1); };
    // Ein Zähler über 0 zählt herunter; wer ihn verbraucht findet, führt an und füllt ihn mit base + rand() % spread.
    auto counted = [&](int& counter, int base, int spread) {
        if (counter-- > 0) return;
        slots = draw(base, spread);
        counter = slots;
    };
    // Die Prüfungen laufen nacheinander wie im Original, nicht als Verzweigung.
    if (creature_class == 14 || one_of(type, {259, 260, 304, 305, 306, 307, 308, 313, 314}))
        counted(counters.bands, 3, 2);  // 0x47D755
    if (creature_class == 9 || one_of(type, {187, 205, 206, 207, 208, 253, 254, 255}))
        counted(counters.bands, 3, 2);                                       // 0x47D83C
    if (type == 326) slots = draw(4, 5);                                     // 0x47D917
    if (one_of(type, {319, 320, 321, 327})) counted(counters.tribes, 4, 5);  // 0x47D95B
    if (type == 567) slots = draw(3, 2);                                     // 0x47DA07
    if (one_of(type, {512, 568, 569, 570})) counted(counters.wolves, 2, 3);  // 0x47DA50
    if (one_of(type, {37, 43, 48, 67, 258})) slots = draw(3, 4);             // 0x47DAFC
    if (one_of(type, {76, 118})) counted(counters.tribes, 4, 2);             // 0x47DB94
    if (type == 146) slots = draw(4, 5);                                     // 0x47DC2F
    if (one_of(type, {140, 141})) counted(counters.tribes, 4, 5);            // 0x47DC73
    if (one_of(type, {212, 342, 343, 349})) slots = draw(3, 4);              // 0x47DD0F
    return slots;
}

int fill_density(int a, int b, int d, int hero_level, int lowest, int highest, const std::function<int32_t()>& rand) {
    const int lo = a * (100 + (a == b && d > 0 ? d / 2 : d)) / 100;
    const int hi = b * (100 + (a == b && d < 0 ? d / 2 : d)) / 100;
    if (hero_level <= lowest) return lo;
    if (hero_level >= highest) return hi;
    if (lo == hi) return lo;
    int from = lo < 0 ? 0 : lo, to = hi < 0 ? 1 : hi;
    if (from > to) {
        const int t = from;
        from = to;
        to = t;
    }
    return from == to ? from : from + rand() % (to - from + 1);
}

std::vector<int32_t> rule_items(const int32_t (&pool)[3], const int32_t (&chance)[3],
                                const std::vector<std::vector<uint32_t>>& pools,
                                const std::function<bool(uint32_t)>& takes_second,
                                const std::function<int32_t()>& rand) {
    uint32_t made[3] = {0, 0, 0};
    for (int slot = 0; slot < 3; ++slot) {
        if (rand() % 100 >= chance[slot] || pool[slot] < 0 || size_t(pool[slot]) >= pools.size()) continue;
        const std::vector<uint32_t>& items = pools[size_t(pool[slot])];
        if (!items.empty()) made[slot] = items.size() == 1 ? items[0] : items[size_t(rand()) % items.size()];
    }
    std::vector<int32_t> out;
    if (!made[0]) return out;
    out.push_back(int32_t(made[0]));
    if (made[1] && takes_second(made[0])) out.push_back(int32_t(made[1]));
    return out;
}

}  // namespace sacred::game
