// Skriptbefehle: Pools, Regionen und Questauswahl (docs/module-script.md).
#include "game/script_host.h"

namespace sacred::game {

bool GameScriptHost::ops_pools(const script::Record& r, const script::CallContext& ctx) {
    (void)r;
    (void)ctx;
    return false;
}

}  // namespace sacred::game
