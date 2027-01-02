#pragma once
// The list of main quest items of an original save (cInventoryEntry, docs/module-interact.md "Liste der
// Hauptquest-Gegenstände"): what the quest book shows and condition 3A asks.
#include <string>
#include <vector>

#include "gamedata/original_save.h"

namespace sacred::game {
class GameSession;
}

namespace sacred::interact {

class Interaction;

// Replaces the session's list. notes gets the items the original lost: an entry without a name key makes it refuse
// every later one (0x5D8402).
void apply_quest_items(const game::GameSession& s, Interaction& in, const OriginalSave& save,
                       std::vector<std::string>& notes);

}  // namespace sacred::interact
