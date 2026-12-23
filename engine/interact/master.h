#pragma once
// The combat master in the interaction (docs/module-hud.md "The combat master"): who he is, his window's bench and
// what goes back to the backpack as it closes.
#include <cstdint>

#include "game/combo_master.h"

namespace sacred::interact {

struct MasterState {
    game::ComboBench combo;
    game::RuneExchange exchange;
    rules::Random random;  // the dice of the rune exchange
    bool open = false;
    uint32_t creature = 0;
    int creature_type = 0;  // his type (portrait)
    uint32_t serial = 0;    // grows with every opening
};

}  // namespace sacred::interact
