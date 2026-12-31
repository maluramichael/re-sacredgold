#pragma once
// The log (sacred.log beside the program and the debugger output), from anvil.
#include "re/log.h"

namespace sacred {
using re::log_line;
using re::log_open;
// The first lines of sacred.log, what a report of a player needs: version of the program and the system.
void log_head(const char* version);
}  // namespace sacred
