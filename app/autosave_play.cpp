#include "autosave_play.h"

#include <cmath>
#include <ctime>

#include "core/log.h"
#include "game/combat.h"
#include "game/session.h"

namespace sacred {

void AutosavePlay::configure(const UiSettings& s, const flow::AutosaveContext& where, double minutes_override) {
    flow::AutosaveConfig c;
    c.on = s.modern_autosave;
    c.minutes = double(s.autosave_minutes);
    c.slots = s.autosave_slots;
    c.wait_combat = s.autosave_wait_combat;
    flow::AutosaveContext w = where;
    if (minutes_override > 0) {
        c.on = true;
        c.minutes = minutes_override;
        w.background = false;  // ausdrücklich verlangt: auch ein Probelauf im Hintergrund speichert
    }
    logic_.configure(flow::effective_config(c, w));
}

void AutosavePlay::reset() {
    logic_.reset();
    now_ = false;
}

bool AutosavePlay::frame(const AutosaveScene& scene, SavePlay& saves, game::GameSession& s, interact::Interaction& in) {
    if (saves.writes() != seen_writes_) {  // F9, Fenster der Spielstände, AutoSave der Quests
        seen_writes_ = saves.writes();
        logic_.saved();
    }
    if (!logic_.config().on) {
        now_ = false;
        return false;
    }
    flow::AutosaveFrame f;
    f.dt = scene.dt;
    const bool alive = !s.has_combat() || !s.combat().hero_dead();
    f.can_save = scene.running && !scene.covered && !scene.loading && s.loaded() && alive;
    f.active = f.can_save && !scene.menu_open;
    f.in_combat = flow::hero_in_combat(s, scene.foes);
    f.save_now = now_;
    now_ = false;
    if (!logic_.update(f)) return false;
    const int slot = flow::Autosave::pick_slot(saves.heads(), logic_.config().slots);
    const bool ok = saves.save(slot, flow::Autosave::name_at(int64_t(std::time(nullptr))), &s, &in);
    seen_writes_ = saves.writes();
    if (ok) {
        slot_ = slot;
        logic_.saved();
    } else {
        logic_.failed();
    }
    log_line("Auto-Save: Platz %d %s", slot, ok ? "geschrieben" : "gescheitert");
    return ok;
}

std::string AutosavePlay::status(bool german) const {
    if (!logic_.config().on)
        return german ? "Auto-Save ist hier aus (Original-Modus, Hintergrund, Gast oder abgeschaltet)"
                      : "Auto-save is off here (original mode, background, guest or switched off)";
    std::string out = german ? "Auto-Save: " : "Auto-save: ";
    if (slot_ >= 0) out += (german ? "zuletzt Platz " : "last in slot ") + std::to_string(slot_) + ", ";
    out += (german ? "nächster in " : "next in ") + std::to_string(std::lround(logic_.seconds_left())) + " s";
    return out;
}

}  // namespace sacred
