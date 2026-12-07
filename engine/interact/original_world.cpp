#include "interact/original_world.h"

#include "game/session.h"
#include "interact/interaction.h"

namespace sacred::interact {
namespace {

// Stadttruhe: ihr Merker +0x14 Bit 0x4000 steht nur, solange ihr Fenster offen ist (0x6ACD80 nimmt ihn zurück).
constexpr uint32_t kTownStash = 5200;

}  // namespace

void apply_original_world(game::GameSession& s, Interaction& in, const OriginalSave& save,
                          std::vector<std::string>& notes) {
    const OriginalWorld& w = save.world;
    if (!s.loaded() || !w.valid) return;
    size_t emptied = 0;
    for (const OriginalObject& o : w.containers) {
        if (!(o.flags & kOriginalContainerEmptied) || o.type == kTownStash) continue;
        in.restore_emptied(int32_t(o.type), game::unit_to_cell(o.x), game::unit_to_cell(o.y), o.floor);
        ++emptied;
    }
    in.sync_poses();
    notes.push_back("Welt: " + std::to_string(emptied) + " geleerte Behälter");
}

}  // namespace sacred::interact
