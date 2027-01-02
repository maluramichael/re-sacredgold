#pragma once
// The help screens of the original (key H, 0x75B4F0): short texts of the game laid over the window that is open. Which
// screen shows follows from the open window, the places are those of the original's 1024x768 picture.
#include <cstdint>
#include <vector>

#include "gamedata/gamedata.h"
#include "ui/ui.h"

namespace sacred::hud {

enum class HelpScreen : uint8_t { World, Inventory, Smith, ComboMaster, Trade, Map, RuneExchange };

struct HelpText {
    float x = 0, y = 0;   // top left corner
    float width = 0;      // the text wraps here
    uint32_t number = 0;  // text number in global.res
};
const std::vector<HelpText>& help_texts(HelpScreen screen);

void draw_help(Ui& ui, const GameData& gd, HelpScreen screen);

}  // namespace sacred::hud
