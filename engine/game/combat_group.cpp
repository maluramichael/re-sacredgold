#include <vector>

#include "game/actors.h"
#include "game/arts.h"
#include "game/combat.h"
#include "game/session.h"

namespace sacred::game {

// Alarm der Gruppe (+0x249, 0x46AE70; docs/module-combat.md "Gruppenalarm"): jedes untätige Mitglied nimmt das Ziel
// des Rufers, den Helden, wenn der tot ist. one_in: die Aufrufer würfeln verschieden oft (0x5442DC jedes zweite,
// 0x535DD3 jedes dritte Mal, 0x5337CE beim Tod immer).
void Combat::alarm_group(const Creature& from, uint32_t target, int one_in) {
    if (from.group == 0 || (one_in > 1 && random_.below(one_in) != 0)) return;
    std::vector<uint32_t> idle;
    for (const Creature& c : s_.population().creatures()) {
        if (c.id == from.id || c.group != from.group || c.gone || c.dead || c.remote) continue;
        if (!c.hostile && (c.flags & 1u) == 0) continue;  // nur Feinde des Helden
        if (c.scripted || c.goto_pending || arts_->holds(c.id) || arts_->converted(c.id)) continue;
        const CreatureFight* f = fight(c.id);
        if (!f || f->phase == CreatureFight::Phase::Idle) idle.push_back(c.id);
    }
    // script_attack ist das Ereignis 0x100 des Originals: Ziel nehmen und angreifen.
    for (const uint32_t id : idle) script_attack(id, target);
}

void Combat::turn_on_hero(Creature& c, CreatureFight& f) {
    if (!f.hostile) return;
    f.target = 0;  // wer eine Kreatur angreift, wendet sich dem Helden zu (eigene Festlegung)
    if (f.phase == CreatureFight::Phase::Idle) {
        f.phase = CreatureFight::Phase::Engaged;
        f.phase_time = 0;
        c.fighting = true;
        c.scripted = false;
        c.goto_pending = false;
        ++stats_.engagements;
    }
    alarm_group(c, f.target, 3);  // 0x535DD3
}

}  // namespace sacred::game
