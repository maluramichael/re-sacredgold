#include "interact/master.h"

#include "core/log.h"
#include "interact/interaction.h"

namespace sacred::interact {

// Talk (0x52AB70): a creature with bit 0x4000 and without a dialogue opens the inventory and the combat master's
// window, after the smith's and the merchant's.
bool Interaction::is_master(const game::Creature& c) const {
    return (c.services & game::kServiceMaster) != 0 && !c.hostile && !c.dead && talk_of(c).empty();
}

bool Interaction::open_master(uint32_t creature_id) {
    const game::Creature* c = creature(creature_id);
    if (!c || !s_.has_character()) return false;
    end_master();
    end_smith();
    end_trade();
    master_.open = true;
    master_.creature = creature_id;
    master_.creature_type = c->type;
    ++master_.serial;
    master_.random.seed(uint32_t(s_.time() * 1000.0) + master_.serial);
    log_line("Kampfmeister: Kreatur %u (Typ %d)", creature_id, c->type);
    return true;
}

// As the window hides, the runes of the slots and the rune made go back into the backpack (seen in the original).
void Interaction::end_master() {
    if (!master_.open) return;
    master_.open = false;
    std::vector<game::InventoryItem> back;
    for (auto& slot : master_.exchange.slots)
        if (slot) back.push_back(*slot);
    if (master_.exchange.made) back.push_back(*master_.exchange.made);
    master_.exchange = game::RuneExchange();
    master_.combo = game::ComboBench();
    if (!s_.has_character()) return;
    std::vector<game::InventoryItem> rest;
    for (const game::InventoryItem& it : back)
        if (!s_.character().inventory().add_item(it)) rest.push_back(it);
    drop_at_creature(rest, master_.creature);
}

void Interaction::check_master() {
    if (!master_.open) return;
    const game::Creature* c = creature(master_.creature);
    if (window_.open || !c || c->gone || !is_master(*c)) end_master();
}

}  // namespace sacred::interact
