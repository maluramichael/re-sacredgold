#pragma once
// What each potion does (0x5CAA60, events 6 to 10 at 0x52ED58; docs/module-rules.md "Potions"). Healing and the belt's
// kinds are in item_rules.h.
#include <cstdint>

#include "rules/balance.h"
#include "rules/combat.h"
#include "rules/item_rules.h"
#include "rules/types.h"

namespace sacred::rules {

enum class PotionEffect : uint8_t { None, Healing, AgainstUndead, Mentor, Antidote, Combos };

struct PotionKind {
    PotionEffect effect = PotionEffect::None;  // None: the original keeps it too (5059 to 5064)
    PotionSize size = PotionSize::Small;
};
PotionKind potion_kind(uint32_t type);

// How long AgainstUndead and Mentor last, 0 for the others.
int potion_seconds(const Balance& b, PotionKind kind, Difficulty d);

// A running poison: value is the damage a second.
struct Poisoning {
    float value = 0;
    double seconds = 0;
    PoisonTicker ticker;

    bool active() const { return seconds > 0; }
    int tick(double dt);  // the damage of this step
    void drink_antidote(PotionSize size);
};

}  // namespace sacred::rules
