#pragma once
// Time and pause without <windows.h>, from anvil; frequency and differences of the counter are not in anvil yet.
#include "platform/counter.h"
#include "re/clock.h"

namespace sacred {
using re::high_res_counter;
using re::now_seconds;
using re::process_id;
using re::sleep_ms;
using re::tick_ms;
}  // namespace sacred
