#pragma once
// Schmied in der Interaktion (docs/module-smith.md): wer schmiedet, die Werkbank und das Ende der Arbeit.
#include <cstdint>

#include "game/smith.h"

namespace sacred::interact {

struct SmithState {
    game::SmithBench bench;
    bool open = false;
    uint32_t creature = 0;  // Schmied, 0 beim Zwerg, der selbst schmiedet
    int creature_type = 0;  // sein Typ (Bildnis)
    uint32_t serial = 0;    // wächst mit jedem Öffnen
};

}  // namespace sacred::interact
