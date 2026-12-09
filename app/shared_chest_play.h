#pragma once
// Gemeinsame Truhe der Anwendung (Karte 3349, wie autosave_play): verbindet die Truhe (game/shared_chest.h), das
// Fenster (hud/shared_chest_window.h) und die Spielstände (save_play.h). Die Truhe gilt nie im Original-Modus, nie
// unter dem Autopiloten und nie als Gast im Mehrspieler (game::shared_chest_active). Geöffnet wird sie über die Zeile
// "Gemeinsame Truhe öffnen" im Reiter Spiel des internen Menüs, nicht im Kampf und nicht bei offenem anderem Fenster.
//
// Der Spielstand des Helden beim Verschieben geht in die rotierenden Plätze des Auto-Saves (flow::Autosave::pick_slot,
// Name "Autosave HH:MM"), nie in einen manuellen Platz oder den Schnellspeicher: die Stände des Spielers bleiben, wie
// sie sind.
#include <string>

#include "game/session.h"
#include "game/shared_chest.h"
#include "hud/shared_chest_window.h"
#include "save_play.h"

namespace sacred {

namespace hud {
class Hud;
struct HudInput;
}  // namespace hud
namespace interact {
class Interaction;
}

// Was die Truhe in der Sitzung braucht, um den Spielstand des Helden zu schreiben.
struct ChestWorld {
    SavePlay& saves;
    game::GameSession& session;
    interact::Interaction& interaction;
    int rotation_slots;  // Zahl der Plätze des Auto-Saves (UiSettings::autosave_slots)
};

class SharedChestPlay {
public:
    // Einstellung und Lauf übernehmen (je Bild); ini_path: die sacred.ini, neben der die Datei der Truhe liegt.
    void configure(bool setting, const game::ChestGate& where, const std::string& ini_path);
    bool active() const { return active_; }
    hud::SharedChestWindow& window() { return window_; }
    const game::SharedChest& chest() const { return chest_; }

    // Die Menüzeile: liest die Datei neu und öffnet das Fenster. Leer, wenn es offen ist, sonst der Grund.
    // other_window: ein Dialog, Händler, Schmied oder eine Karte ist offen.
    std::string open(const game::GameSession& s, bool german, bool other_window);
    void close() { window_.close(); }
    // Vor Hud::frame.
    hud::ChestFrame before_hud(Ui& ui, hud::HudInput& in, hud::Hud& hud, const ChestWorld& world);

private:
    game::SharedChest chest_;
    hud::SharedChestWindow window_;
    std::string path_;
    bool active_ = false;
};

}  // namespace sacred
