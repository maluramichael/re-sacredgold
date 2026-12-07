#pragma once
// Spielstände der Anwendung (wie net_play für den Mehrspieler): verbindet die Dateien (flow/save_store.h), den Zustand
// der Sitzung (game/savegame.h, interact/interact_save.h) und das Fenster der Spielstände (ui/frontend.h). Dateien im
// Ordner save neben der Exe. Die Übergänge des Ablaufs (Laden anstoßen, Hauptmenü) bleiben bei der Sitzung.
// Dazu die Spielstände des Originals (Save/GAMEnn.PAK im Spielordner, gamedata/original_save.h): sie stehen in der
// Liste mit, werden nur gelesen und beim Laden auf die Sitzung angewendet (game/original_load.h).
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "flow/save_store.h"
#include "game/session.h"
#include "gamedata/original_save.h"
#include "ui/frontend.h"

namespace sacred {

namespace interact {
class Interaction;
}

class SavePlay {
public:
    SavePlay();

    // Liste für das Fenster der Spielstände (Name, Dateiname, Datumszeile, Bild).
    std::vector<SaveInfo> list(const Frontend& fe) const;
    // Eigener Ordner statt save neben der Exe (Autopilot).
    void set_dir(std::string dir) { store_ = SaveStore(std::move(dir)); }
    // Ordner der Spielstände des Originals; ohne Aufruf werden keine gezeigt.
    void set_original_dir(std::string dir) { original_dir_ = std::move(dir); }
    // Spielbild für den nächsten Spielstand (flow/save_store.h).
    SavePicture& picture() { return picture_; }
    // slot -1: erster freier Platz. Ohne geladene Sitzung passiert nichts. Stände des Originals werden nie
    // geschrieben oder gelöscht.
    void save(int slot, const std::string& name, const game::GameSession* s, const interact::Interaction* in);
    void erase(int slot);
    // Liest den Spielstand und merkt ihn zum Zurückspielen; hero bekommt die Wahl, mit der die Sitzung zu laden ist.
    bool begin_load(int slot, game::HeroChoice* hero);
    bool pending() const { return !pending_.empty() || original_ != nullptr; }
    void cancel_pending() { pending_.clear(), original_.reset(); }  // das Laden der Sitzung ist gescheitert
    uint32_t pending_seed() const { return seed_; }
    // Nach dem Laden der Sitzung: Zustand zurückspielen. false bei Fehler (Meldung im Log); danach ist nichts offen.
    bool apply_pending(game::GameSession& s, interact::Interaction& in);

private:
    bool begin_load_original(int number, game::HeroChoice* hero);

    SaveStore store_;
    std::string original_dir_;
    std::unique_ptr<OriginalSave> original_;  // gemerkter Stand des Originals
    SavePicture picture_;
    std::vector<uint8_t> pending_;
    uint32_t seed_ = 1;
};

}  // namespace sacred
