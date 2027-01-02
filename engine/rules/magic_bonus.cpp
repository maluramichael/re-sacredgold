#include "rules/magic_bonus.h"

#include <algorithm>
#include <array>

#include "gamedata/gamedata.h"
#include "rules/character.h"

namespace sacred::rules {

namespace {

constexpr size_t kLists = 34;

const std::array<std::vector<uint32_t>, kLists> bonus_lists = {{
    // 1 to 13: skills, by weapon and class
    {601, 613, 624, 611, 626, 619, 600, 614, 616, 615, 617, 625, 618, 627,
     604, 605, 623, 606, 603, 602, 612, 609, 610, 607, 608, 622, 621, 620},
    {601, 624, 622},
    {609, 610, 607, 608},
    {604, 605, 623, 606, 603, 602, 612},
    {621, 620},
    {601, 624, 609, 610, 607, 608},
    {613, 611, 614, 616, 615, 617},
    {601, 626, 625, 612, 607, 622},
    {601, 624, 606, 613, 618, 607},
    {601, 624, 605, 613, 600, 609},
    {601, 624, 619, 627, 610, 608},
    {601},
    {601},
    // 14 to 34: combat arts and spells
    {36, 38, 39, 40, 41, 42, 37, 3,  1019, 21, 20, 19, 17, 18, 15, 13, 22, 5, 24,
     23, 11, 2,  25, 16, 26, 28, 29, 1,    33, 27, 34, 35, 4,  7,  30, 31, 32},
    {1001, 1002, 1000, 1009},
    {1003, 1013, 1012, 1010, 1014, 1015, 1016, 1001, 1002, 1000, 1009},
    {1019, 21, 20, 19, 17, 18, 15, 13, 22},
    {1001, 1002, 1009, 1020, 1054, 1017, 1069, 1018},
    {36, 38, 39, 40, 41, 42, 37, 3},
    {1006, 1007, 1008, 1004, 1005, 1000, 1001, 1002},
    {1042, 1043, 1044, 1045, 1046, 1068, 1065, 1066, 1067},
    {1051, 1052, 1053, 1048, 1049, 1047, 1050},
    {1030, 1031, 1033, 1032, 1034, 1035, 1036, 1037},
    {1022, 1024, 1026, 1028, 1025, 1027, 1029, 1000, 1001, 1002, 1009},
    {5, 24, 23, 11, 2, 25, 16, 26, 28, 29, 1, 33, 27, 34, 35, 4, 7, 30, 31, 32},
    {5, 24, 23, 11},
    {2, 25, 16, 26},
    {27, 34, 35, 4},
    {28, 29, 1, 33},
    {7, 30, 31, 32},
    {1078, 1079, 1080, 1082, 1083, 1084, 1089},
    {1087, 1086, 1085, 55, 56, 57, 58, 59},
    {1094, 1097, 1098, 1099, 1100},
    {60, 62, 63, 64, 65, 66, 67},
}};

struct ArtRange {
    uint32_t first, last;
    int hero_type;
};

constexpr ArtRange kArtRanges[] = {
    {1, 2, kMage},
    {3, 3, kWoodElf},
    {4, 5, kMage},
    {7, 7, kMage},
    {11, 11, kMage},
    {13, 13, kSeraphim},
    {15, 15, kSeraphim},
    {16, 16, kMage},
    {17, 22, kSeraphim},
    {23, 35, kMage},
    {36, 42, kWoodElf},
    {55, 59, kDwarf},
    {60, 67, kDaemon},
    {1003, 1003, kGladiator},
    {1004, 1008, kWoodElf},
    {1010, 1010, kGladiator},
    {1012, 1016, kGladiator},
    {1017, 1020, kSeraphim},
    {1022, 1022, kVampiressDay},
    {1023, 1023, kVampiressNight},
    {1024, 1024, kVampiressDay},
    {1025, 1025, kVampiressNight},
    {1026, 1026, kVampiressDay},
    {1027, 1027, kVampiressNight},
    {1028, 1028, kVampiressDay},
    {1029, 1041, kVampiressNight},
    {1042, 1053, kDarkElf},
    {1054, 1054, kSeraphim},
    {1057, 1059, kGladiator},
    {1061, 1063, kWoodElf},
    {1065, 1068, kDarkElf},
    {1069, 1072, kSeraphim},
    {1073, 1076, kVampiressDay},
    {1078, 1080, kDwarf},
    {1082, 1089, kDwarf},
    {1090, 1102, kDaemon},
};

}  // namespace

const std::vector<uint32_t>& bonus_list(uint32_t number) {
    static const std::vector<uint32_t> none;
    return number >= 1 && number <= kLists ? bonus_lists[number - 1] : none;
}

int art_hero_type(uint32_t effect) {
    for (const ArtRange& a : kArtRanges)
        if (effect >= a.first && effect <= a.last) return a.hero_type;
    return 0;
}

uint16_t art_condition(const ItemValues& v, uint32_t effect) {
    if ((v.flags & kAllHeroesMask) != kAllHeroesMask) return 0;
    return uint16_t(art_hero_type(effect) << 8);
}

namespace {

// What an entry that hit gives: its effect and the class it is for; no effect leaves the slot empty.
struct DrawnEffect {
    const WeaponModBonus* entry = nullptr;
    uint32_t effect = 0;
    uint16_t condition = 0;
};

DrawnEffect draw_effect(Random& r, const WeaponModBonus& e, const ItemValues& v) {
    const uint16_t condition = uint16_t(e.v[0] >> 16);
    if (e.v[3] == 0) return {&e, e.v[1], condition};
    const std::vector<uint32_t>& effects = bonus_list(e.v[3]);
    if (effects.empty()) return {};  // the file names no such list
    const uint32_t effect = effects[size_t(r.roll(0, int(effects.size()) - 1))];
    return {&e, effect, uint16_t(condition | art_condition(v, effect))};
}

int roll_value(const Balance& b, Random& r, const DrawnEffect& drawn, const MagicRoll& item) {
    const WeaponModBonus& e = *drawn.entry;
    const int16_t lo = int16_t(e.v[2] & 0xFFFF), hi = int16_t(e.v[2] >> 16);
    const uint32_t id = drawn.effect & 0xFFFF;
    const float fac = difficulty_factor(item.difficulty);
    float value = float(r.roll(lo, hi)) * fac;
    if ((drawn.effect >> 16) != 0)
        value = std::min(value, b.effect_record(id, 0) * fac);
    else if (b.effect_record(id, 2) < 1.1920929e-7f)
        value = std::min(value, b.effect_record(id, 3) * fac);
    else
        value = float(item.level + 9) * fac * value * 0.01f;
    // A skill or an art grows by the level alone. The original asks the effect of the entry, which is 0 for a list: a
    // skill from a list takes the divisor of the arts (0x5D4FE6).
    const uint32_t entry = e.v[1] & 0xFFFF;
    if (entry >= 600 && entry <= 798) return std::max(1, (item.level + 9) / (e.v[5] ? int(e.v[5]) : 10));
    if (entry <= 200) return std::max(1, (item.level + 9) / (e.v[4] ? int(e.v[4]) : 20));
    return static_cast<int>(std::max(1.0f, value));
}

}  // namespace

void roll_magic_bonus(const Balance& b, Random& r, const MagicRoll& item, ItemValues& v) {
    for (const WeaponModBonus& e : item.item_template.bonuses) {
        const int chance = int(e.v[0] & 0xFFFF);
        const int roll = r.roll(0, 99);
        if (chance <= roll) continue;
        // Eight entries of the file name neither an effect nor a list. The original leaves a value without an effect
        // there, which nothing reads; here the slot stays empty.
        const DrawnEffect drawn = draw_effect(r, e, v);
        if (drawn.effect == 0) return;
        const int value = roll_value(b, r, drawn, item);
        for (int s = 0; s < 8; ++s) {
            if (v.bonus_condition[s] != 0 || v.bonus_effect[s] != 0) continue;
            v.bonus_condition[s] = drawn.condition;
            v.bonus_effect[s] = drawn.effect;
            v.bonus_value[s] = int16_t(value);
            return;
        }
        return;
    }
}

}  // namespace sacred::rules
