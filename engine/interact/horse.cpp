#include "core/log.h"
#include "game/horses.h"
#include "interact/interaction.h"

namespace sacred::interact {

// Ein Klick auf einen Pferdehändler (Marke 64, Gesprächsmarke 180.000) oder auf ein Pferd (Klasse 4 von Creature.pak):
// ein feiles Pferd (Marke 100.000 oder mehr) zeigt das Fenster zum Kaufen, jedes andere lebende Pferd wird bestiegen.
bool Interaction::is_horse_target(const game::Creature& c) const {
    if (!s_.has_horses() || c.gone || c.dead) return false;
    const game::Horses& hs = s_.horses();
    if (hs.is_trader(c)) return talk_of(c).empty();
    return hs.is_horse(c) && !c.hostile && c.id != hs.mount();
}

bool Interaction::open_horse(uint32_t creature_id) {
    const game::Creature* c = creature(creature_id);
    if (!c || !s_.has_horses() || !s_.has_character()) return false;
    game::Horses& hs = s_.horses();
    // Das Fenster verweigert ein Pferd, das geritten wird (0x529930).
    if (hs.riding()) return false;
    end_trade();
    end_smith();
    end_master();
    horse_ = HorseWindowState();
    if (hs.is_trader(*c)) {
        horse_.trader = creature_id;
        horse_.horse = hs.own();
        horse_.state = hs.deal_state(c, nullptr);
    } else {
        horse_.horse = creature_id;
        horse_.state = hs.deal_state(nullptr, c);
    }
    if (horse_.state == game::HorseDeal::None) return false;
    horse_.open = true;
    ++horse_.serial;
    log_line("Pferdefenster: Zustand %d, Händler %u, Pferd %u", int(horse_.state), horse_.trader, horse_.horse);
    return true;
}

void Interaction::check_horse() {
    if (!horse_.open) return;
    const game::Creature* t = horse_.trader ? creature(horse_.trader) : nullptr;
    const game::Creature* h = horse_.horse ? creature(horse_.horse) : nullptr;
    // Fort, tot, in einem Gespräch oder vom Helden weit weg: das Fenster schließt.
    const game::Creature* at = t ? t : h;
    if (window_.open || !at || at->gone || hero_distance(at->x, at->y) > 1500.0 || s_.horses().riding()) end_horse();
}

// Knopf des Fensters: Kaufen auf einem Pferd (0x6BE666), Verkaufen auf dem Händler (0x6BE507). Beide schließen es.
bool Interaction::horse_deal() {
    if (!horse_.open || !s_.has_horses()) return false;
    game::Horses& hs = s_.horses();
    bool ok = false;
    if (horse_.state == game::HorseDeal::HorseBuy) ok = hs.buy(horse_.horse);
    if (horse_.state == game::HorseDeal::TraderSell) ok = hs.sell(horse_.trader);
    if (ok || horse_.state == game::HorseDeal::TraderSell) end_horse();
    return ok;
}

// Heilen: das Pferd des Händlers bekommt sein höchstes Leben, der Preis geht vom Gold (0x6BE45E); das Fenster bleibt.
bool Interaction::horse_heal() {
    if (!horse_.open || horse_.state != game::HorseDeal::TraderSell || !s_.has_horses()) return false;
    return s_.horses().heal(horse_.trader);
}

bool Interaction::horse_key() {
    if (!s_.has_horses() || window_.open || horse_.open) return false;
    game::Horses& hs = s_.horses();
    if (hs.riding()) return s_.game().hero().anim == game::Gait::Stand && hs.dismount();
    const game::Creature* c = creature(hs.own());
    if (!c) return false;
    // Das Original sendet das Aufsitzen innerhalb von 250, sonst den Ruf (0x6D6C70).
    if (hero_distance(c->x, c->y) <= 250.0) return click_creature(c->id);
    return hs.call();
}

bool Interaction::mount_horse_now(uint32_t horse) {
    if (!s_.has_horses()) return false;
    game::Horses& hs = s_.horses();
    if (hs.riding()) {
        last_mount_ = game::MountResult::Riding;
        if (horse != hs.mount()) return false;
        return hs.dismount();
    }
    last_mount_ = hs.can_mount(horse);
    if (last_mount_ != game::MountResult::Ok) {
        log_line("Aufsitzen: nicht möglich (Grund %d)", int(last_mount_));
        return false;
    }
    return hs.mount_horse(horse);
}

}  // namespace sacred::interact
