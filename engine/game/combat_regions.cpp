// A kill and the counter of its region (region_kills.h).
#include "game/combat.h"
#include "game/region_kills.h"
#include "game/session.h"

namespace sacred::game {

// Where the dead creature lies decides, not where the hero stands (0x424250 takes its position).
void Combat::count_region_kill(const Creature& c) {
    if (c.type == RegionKills::kNotCounted) return;
    const SectorKey* sector = s_.store().archive().find(c.sector_x(), c.sector_y());
    if (!sector) return;
    const RegionKills::Call call = s_.region_kills().count(sector->area);
    if (call.region == 0) return;
    s_.host().notify(call.last ? "UI_REGION_ANCARIA" : "UI_REGION_FINALBATTLE");
    calls_.push_back({0, "RegionCounterZero" + std::to_string(call.region), false});
}

}  // namespace sacred::game
