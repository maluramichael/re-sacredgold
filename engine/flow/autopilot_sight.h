#pragma once
// What the autopilot sees around the hero (docs/durchspielen.md): distances in cells, creatures and objects by their
// id, who fights him and who stands in his way. Only reads the state.
#include <cstdint>
#include <set>
#include <vector>

#include "game/coords.h"

namespace sacred::game {
class GameSession;
struct Creature;
struct WorldObject;
}  // namespace sacred::game

namespace sacred::flow {

// Distance of two cells, the larger of the two directions.
int cells(int ax, int ay, int bx, int by);

// nullptr when there is none or it is gone.
const game::Creature* creature_by_id(game::GameSession& s, uint32_t id);
const game::WorldObject* object_by_id(game::GameSession& s, uint32_t id);

// No creature left to attack within radius cells of the place.
bool clear_of_enemies(game::GameSession& s, int cx, int cy, int radius);

// The creature is in a fight and not on the run.
bool engaged(game::GameSession& s, uint32_t id);

// The creature to strike among those that fight the hero within radius cells: the one with the least health left, so
// that he brings down one after the other instead of spreading his blows; the nearer one when equal. 0: none.
uint32_t attacker(game::GameSession& s, int radius);

// The enemy fights somebody else, not the hero.
bool fights_friend(game::GameSession& s, uint32_t id);

// The nearest enemy within radius cells that fights somebody else, one the hero may have to save. Leaves out those in
// refused; 0: none.
uint32_t friends_foe(game::GameSession& s, int radius, const std::set<uint32_t>& refused);

// How many fight him within radius cells.
int pursuers(game::GameSession& s, int radius);

// The hardest blow (all kinds of damage, after his resistance) of a boss or one with twice his health who fights him
// within radius cells, 0 without: a dragon's first bite can kill before it is measured.
int giant_blow(game::GameSession& s, int radius);

// Where the living enemies stand that he could fight, for a way round them.
std::vector<game::CellPos> enemies(game::GameSession& s);

// The nearest enemy that does not fight yet (sleeps, watches, guards): a player attacks it when it stands in his way
// instead of clicking next to it. Leaves out those in refused; 0: none.
uint32_t blocker(game::GameSession& s, int radius, const std::set<uint32_t>& refused);

}  // namespace sacred::flow
