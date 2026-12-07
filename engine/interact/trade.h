#pragma once
// Händler in der Interaktion (docs/module-interact.md "Händler"): Zustand des Handels und sein Abschnitt "TRAD"
// im Spielstand (Sortiment, Würfel und die Dienste der Kreaturen, die der Stand der Sitzung nicht kennt).
#include <cstdint>

#include "core/bytes.h"
#include "game/savegame.h"
#include "rules/random.h"
#include "rules/shop.h"

namespace sacred::game {
class GameSession;
}

namespace sacred::interact {

class Interaction;

struct TradeState {
    rules::ShopStock stock;  // ein Sortiment für alle Händler (die Waren des zuletzt angesprochenen)
    rules::Random random{1};
    uint32_t creature = 0;  // Händler, dessen Fenster offen ist, 0 keiner
    int creature_type = 0;  // sein Typ (Bildnis)
    uint32_t serial = 0;    // wächst mit jedem Ansprechen
};

constexpr uint32_t kTradeSaveTag = game::save_tag('T', 'R', 'A', 'D');

game::SaveSection save_trade(const game::GameSession& s, const Interaction& in);

// Gelesener Abschnitt, damit ein beschädigter Stand nichts ändert; apply erst nach der Sitzung.
struct TradeStage {
    struct Placed {
        int page = 0, x = 0, y = 0;
        rules::ShopItem item;
    };
    uint64_t merchant = 0;
    int merchant_level = 1;
    uint32_t random = 1;
    std::vector<Placed> items;
    std::vector<std::pair<uint32_t, uint32_t>> services;  // (Kreatur, Bits +0x200)
};
// Wirft bei einem beschädigten Abschnitt; ein leerer ByteView (Stand ohne Abschnitt) gibt ein leeres Sortiment.
TradeStage read_trade(ByteView body);
void apply_trade(game::GameSession& s, Interaction& in, TradeStage stage);

}  // namespace sacred::interact
