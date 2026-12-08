// Skriptbefehle: Gegenstände, Belohnungen und Kartenzeichen (docs/module-script.md).
#include "game/script_host.h"

namespace sacred::game {

bool GameScriptHost::ops_items(const script::Record& r, const script::CallContext& ctx) {
    (void)r;
    (void)ctx;
    return false;
}

}  // namespace sacred::game
