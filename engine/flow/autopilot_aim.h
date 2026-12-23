#pragma once
// Where the autopilot clicks to step onto one certain cell (route command "gate", docs/durchspielen.md): a trigger area
// can be a single cell, and a click that counts as near enough leaves him swinging next to it (SAC-5930).
#include <functional>
#include <vector>

#include "game/coords.h"
#include "game/terrain.h"

namespace sacred::flow {

// The cell a click at the pixel would walk to; false when it would hit something else or no ground.
using GroundPick = std::function<bool(float x, float y, game::CellPos& under)>;

// A pixel whose click walks to exactly this cell. x, y: the middle of the cell on the screen, then the pixel found.
// Another cell can lie in front of the middle (slopes, stairs), so it also tries the rest of the tile.
bool aim_at_cell(const GroundPick& ground, const game::CellPos& cell, float& x, float& y);

// Cells close behind the gate, as seen from the hero: his way there leads over the gate. When he already stands on it
// (a trigger area only fires when he walks in), every cell he can reach nearby.
std::vector<game::CellPos> cells_behind(game::Terrain& t, const game::CellPos& hero, const game::CellPos& gate);

}  // namespace sacred::flow
