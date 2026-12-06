#pragma once
// Spielstände der Anwendung (wie net_play für den Mehrspieler): verbindet die Dateien (flow/save_store.h), den Zustand
// der Sitzung (game/savegame.h, interact/interact_save.h) und das Fenster der Spielstände (ui/frontend.h). Dateien im
// Ordner save neben der Exe. Die Übergänge des Ablaufs (Laden anstoßen, Hauptmenü) bleiben bei der Sitzung.
#include <cstdint>
#include <string>
#include <vector>

#include "flow/save_store.h"
#include "game/session.h"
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
    // Alle Sekunde ein Spielbild verkleinert merken; das nimmt der nächste Spielstand.
    bool wants_picture(double now) const { return now - picture_time_ > 1.0; }
    void take_picture(double now, const Image& frame);
    // Beim Sprung in eine andere Sitzung: das gemerkte Bild gehört zur alten.
    void forget_picture() {
        picture_ = Image();
        picture_time_ = -10;
    }
    // slot -1: erster freier Platz. Ohne geladene Sitzung passiert nichts.
    void save(int slot, const std::string& name, const game::GameSession* s, const interact::Interaction* in);
    void erase(int slot);
    // Liest den Spielstand und merkt ihn zum Zurückspielen; hero bekommt die Wahl, mit der die Sitzung zu laden ist.
    bool begin_load(int slot, game::HeroChoice* hero);
    bool pending() const { return !pending_.empty(); }
    void cancel_pending() { pending_.clear(); }  // das Laden der Sitzung ist gescheitert
    uint32_t pending_seed() const { return seed_; }
    // Nach dem Laden der Sitzung: Zustand zurückspielen. false bei Fehler (Meldung im Log); danach ist nichts offen.
    bool apply_pending(game::GameSession& s, interact::Interaction& in);

private:
    SaveStore store_;
    Image picture_;
    double picture_time_ = -10;
    std::vector<uint8_t> pending_;
    uint32_t seed_ = 1;
};

}  // namespace sacred
