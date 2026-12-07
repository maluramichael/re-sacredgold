#include "hud/trade_screen.h"

#include "hud/hud.h"
#include "interact/interaction.h"

namespace sacred::hud {

MerchantFrame TradeScreen::before_hud(Ui& ui, HudInput& in, Hud& hud, interact::Interaction& interaction,
                                      game::HeroCharacter& hero) {
    interact::TradeState& t = interaction.trade();
    if (!t.creature) {
        window_.close();
        return {};
    }
    if (t.serial != seen_ || !window_.is_open()) {
        seen_ = t.serial;
        hud.set_inventory_open(true, &hero);
        window_.open(t.creature_type);
    } else if (!hud.inventory_open()) {
        interaction.end_trade();
        window_.close();
        return {};
    }
    MerchantFrame out = window_.frame(ui, in, hero, t.stock, interaction.loot_tables());
    if (out.modal) {
        // Die Rückfrage nimmt die ganze Oberfläche für sich (0x6DD450).
        in = HudInput{};
    } else {
        if (out.click_used) in.left_pressed = in.right_pressed = false;
        if (out.escape_used) in.key_escape = false;
    }
    return out;
}

}  // namespace sacred::hud
