#include "shared_chest_play.h"

#include <ctime>

#include "core/log.h"
#include "flow/autosave.h"
#include "flow/fight_music.h"
#include "game/combat.h"
#include "hud/hud.h"
#include "interact/interaction.h"

namespace sacred {

void SharedChestPlay::configure(bool setting, const game::ChestGate& where, const std::string& ini_path) {
    active_ = game::shared_chest_active(setting, where);
    path_ = game::shared_chest_path(ini_path);
    if (!active_) window_.close();
}

std::string SharedChestPlay::open(const game::GameSession& s, bool german, bool other_window) {
    if (!active_)
        return german ? "Die gemeinsame Truhe gilt hier nicht (Original-Modus, Autopilot, Gast oder abgeschaltet)"
                      : "The shared chest is off here (original mode, autopilot, guest or switched off)";
    if (!s.loaded() || !s.has_character() || (s.has_combat() && s.combat().hero_dead()))
        return german ? "Kein lebender Held" : "No living hero";
    if (flow::hero_in_combat(s, flow::survey_foes(s))) return german ? "Nicht im Kampf" : "Not during a fight";
    if (other_window) return german ? "Erst das andere Fenster schließen" : "Close the other window first";
    if (window_.is_open()) return std::string();
    std::string why;
    // Ein noch nicht geschriebener Stand der Truhe (eine Entnahme, deren Datei scheiterte) geht vor der Datei.
    if (chest_.dirty() && chest_.save(path_)) log_line("Gemeinsame Truhe: ausstehender Stand geschrieben");
    if (!chest_.dirty() && !chest_.load(path_, &why)) {
        log_line("Gemeinsame Truhe: %s nicht lesbar: %s (zur Seite gelegt als .defekt, leere Truhe)", path_.c_str(),
                 why.c_str());
        return german ? "Datei der Truhe war beschädigt (gesichert als .defekt), die Truhe ist leer"
                      : "The chest file was damaged (kept as .defekt), the chest is empty";
    }
    window_.open();
    return std::string();
}

hud::ChestFrame SharedChestPlay::before_hud(Ui& ui, hud::HudInput& in, hud::Hud& hud, SavePlay& saves,
                                            game::GameSession& s, interact::Interaction& interaction,
                                            int rotation_slots) {
    if (!window_.is_open()) return {};
    game::ChestIo io;
    io.write_chest = [this](game::SharedChest& c) { return c.save(path_); };
    // Der Spielstand des Helden in den nächsten Platz des Auto-Saves (Rotation), nie in einen manuellen.
    io.save_hero = [&]() {
        const int slot = flow::Autosave::pick_slot(saves.heads(), rotation_slots);
        return saves.save(slot, flow::Autosave::name_at(int64_t(std::time(nullptr))), &s, &interaction);
    };
    const hud::ChestFrame f = window_.before_hud(ui, in, hud, s.character(), chest_, io);
    if (!f.message.empty()) log_line("Gemeinsame Truhe: %s", f.message.c_str());
    return f;
}

}  // namespace sacred
