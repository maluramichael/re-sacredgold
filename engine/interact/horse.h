#pragma once
// Pferde in der Interaktion (docs/module-horses.md): das Pferdefenster auf einem Pferdehändler oder einem Pferd und das
// Aufsitzen auf Klick. Ohne Fenster und Renderer; gezeichnet wird in hud/horse_window.cpp.
#include <cstdint>

#include "game/horses.h"

namespace sacred::interact {

struct HorseWindowState {
    bool open = false;
    uint32_t trader = 0;  // Händler, auf dem das Fenster geöffnet wurde, sonst 0
    uint32_t horse = 0;   // Pferd, auf dem es geöffnet wurde, sonst das eigene des Helden (beim Händler)
    game::HorseDeal state = game::HorseDeal::None;
    uint32_t serial = 0;  // wächst mit jedem Öffnen
};

}  // namespace sacred::interact
