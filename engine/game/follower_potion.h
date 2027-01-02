#pragma once
// The healing potion for a follower (key B, 0x612FA0).
#include <cstdint>

namespace sacred::game {

class GameSession;

// The follower who gets it: of those below 99 % of their health the one with the smallest full health, 0 none.
uint32_t follower_for_potion(GameSession& s);
// Gives that follower a healing potion out of the backpack. The type of the potion, 0 when nothing was given.
uint32_t heal_follower(GameSession& s);

}  // namespace sacred::game
