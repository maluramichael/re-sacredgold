#pragma once
// The autopilot and the "gate" steps of a route (docs/durchspielen.md): whether a teleport has already taken the hero
// where one of them leads, before the route got to it.
#include <cstddef>

#include "flow/autopilot.h"
#include "game/coords.h"

namespace sacred::flow {

// A hero on this cell stands where this "gate <x> <y> <tx> <ty>" leads, and the way there is a teleport, not a step.
bool beyond_gate(const game::CellPos& at, const RouteStep& gate);

// A jump from one cell to the other in step `index` went through the next gate of the section: the index of that gate,
// else `index`. Only steps that fight, walk or wait may lie before it: what checks or fetches something is never left
// out.
size_t gate_taken_early(const RouteSection& section, size_t index, const game::CellPos& from, const game::CellPos& to);

// The steps from `index` up to the one at `gate` only bring him to that gate, nothing in them is left to do on this
// side.
bool only_leads_to(const RouteSection& section, size_t index, size_t gate);

}  // namespace sacred::flow
