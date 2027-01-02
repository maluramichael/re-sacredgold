#include "rules/potions.h"

#include <algorithm>

namespace sacred::rules {

namespace {

// Percent of the poison an antidote takes (0x5CAA60, event 8). From 90 on nothing is left (0x582D50).
int antidote_percent(PotionSize size) {
    constexpr int kPercent[] = {25, 50, 100};
    return kPercent[size_t(size)];
}
constexpr int kCuresFrom = 90;

}  // namespace

PotionKind potion_kind(uint32_t type) {
    if (const int size = healing_potion_size(type); size >= 0) return {PotionEffect::Healing, PotionSize(size)};
    switch (type) {
        case 5168:
            return {PotionEffect::AgainstUndead, PotionSize::Small};
        case 5142:
            return {PotionEffect::AgainstUndead, PotionSize::Medium};
        case 5137:
            return {PotionEffect::AgainstUndead, PotionSize::Large};
        case 5169:
            return {PotionEffect::Mentor, PotionSize::Small};
        case 5143:
            return {PotionEffect::Mentor, PotionSize::Medium};
        case 5138:
            return {PotionEffect::Mentor, PotionSize::Large};
        case 5170:
            return {PotionEffect::Antidote, PotionSize::Small};
        case 5144:
            return {PotionEffect::Antidote, PotionSize::Medium};
        case 5139:
            return {PotionEffect::Antidote, PotionSize::Large};
        case 5172:
            return {PotionEffect::Combos, PotionSize::Small};
        case 5146:
            return {PotionEffect::Combos, PotionSize::Medium};
        case 5141:
            return {PotionEffect::Combos, PotionSize::Large};
        default:
            return {};
    }
}

int potion_seconds(const Balance& b, PotionKind kind, Difficulty d) {
    if (kind.effect != PotionEffect::AgainstUndead && kind.effect != PotionEffect::Mentor) return 0;
    const uint32_t first = kind.effect == PotionEffect::Mentor ? bal::kMentorSeconds : bal::kAgainstUndeadSeconds;
    return int(b.f(first + uint32_t(kind.size) * bal::kPotionSecondsRow, int(d)));
}

int Poisoning::tick(double dt) {
    if (!active()) return 0;
    const int damage = ticker.tick(value, float(dt));
    seconds -= dt;
    if (!active()) *this = Poisoning();
    return damage;
}

void Poisoning::drink_antidote(PotionSize size) {
    const int percent = antidote_percent(size);
    if (percent >= kCuresFrom)
        *this = Poisoning();
    else
        value -= float(percent) * value * 0.01f;
}

}  // namespace sacred::rules
