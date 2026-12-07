#include "rules/balance.h"

namespace sacred::rules {

float difficulty_factor(Difficulty d) {
    static const float k[kDifficulties] = {1.0f, 1.34f, 1.67f, 2.0f, 2.34f};
    const int i = int(d);
    return i >= 0 && i < kDifficulties ? k[i] : 1.0f;
}

uint32_t hero_class_bit(int hero_class) {
    switch (hero_class) {
        case kSeraphim:
            return 0x1;
        case kGladiator:
            return 0x2;
        case kMage:
            return 0x4;
        case kDarkElf:
            return 0x8;
        case kWoodElf:
            return 0x10;
        case kVampiressDay:
        case kVampiressNight:
            return 0x20;
        case kDwarf:
            return 0x400000;
        case kDaemon:
            return 0x800000;
        default:
            return 0;
    }
}

float Balance::effect_record(uint32_t effect, int k) const {
    uint32_t row;
    if (effect >= 800 && effect <= 869)
        row = effect - 800;
    else if (effect < 200)
        row = 70;
    else if (effect > 999)
        row = 71;
    else if (effect >= 600 && effect <= 799)
        row = 72;
    else
        row = 73;
    return f(bal::EffectRecords + row * 24u + 4u * uint32_t(k));
}

}  // namespace sacred::rules
