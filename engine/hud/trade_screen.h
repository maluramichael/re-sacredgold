#pragma once
// Bindeglied zwischen der Interaktion (wer handelt), der Oberfläche (Inventar) und dem Händlerfenster
// (docs/module-hud.md "Händlerfenster"): Ansprechen öffnet Inventar und Fenster, mit dem Inventar schließt auch
// der Handel.
#include <cstdint>

#include "hud/merchant_window.h"

namespace sacred {
namespace interact {
class Interaction;
}
}  // namespace sacred

namespace sacred::hud {

class Hud;

class TradeScreen {
public:
    MerchantWindow& window() { return window_; }
    const MerchantWindow& window() const { return window_; }

    // Vor Hud::frame: wertet die Eingabe für das Händlerfenster aus und nimmt aus `in`, was ihm gehört.
    MerchantFrame before_hud(Ui& ui, HudInput& in, Hud& hud, interact::Interaction& interaction,
                             game::HeroCharacter& hero);

private:
    MerchantWindow window_;
    uint32_t seen_ = 0;  // TradeState::serial des offenen Fensters
};

}  // namespace sacred::hud
