#include "interact/smith.h"

#include "core/log.h"
#include "interact/interaction.h"

namespace sacred::interact {

// Gespräch (0x52AB70): eine Kreatur mit Bit 0x1000 und ohne Dialog öffnet Inventar und Schmiedefenster, vor Handel
// und Kampfmeister.
bool Interaction::is_smith(const game::Creature& c) const {
    return (c.services & game::kServiceSmith) != 0 && !c.hostile && !c.dead && talk_of(c).empty();
}

bool Interaction::open_smith(uint32_t creature_id) {
    const game::Creature* c = creature(creature_id);
    if (!c || !s_.has_character()) return false;
    end_smith();
    end_trade();
    end_master();
    const rules::Difficulty d = s_.has_combat() ? s_.combat().difficulty() : rules::Difficulty::Bronze;
    smith_.open = true;
    smith_.creature = creature_id;
    smith_.creature_type = c->type;
    smith_.bench = game::SmithBench();
    smith_.bench.tier = rules::smith_tier(d, uint32_t(c->type));
    ++smith_.serial;
    log_line("Schmied: Kreatur %u (Typ %d, Stufe %d)", creature_id, c->type, smith_.bench.tier);
    return true;
}

// Der Knopf im Ausrüstungsfenster des Zwergs (0x6B6690): der Held ist der Schmied.
bool Interaction::open_own_smithy() {
    if (!s_.has_character() || window_.open || trading()) return false;
    const game::HeroCharacter& hero = s_.character();
    const int skill = game::smithing_skill(hero);
    if (hero.hero_class() != rules::kDwarf || skill <= 0) return false;
    end_smith();
    end_master();
    smith_.open = true;
    smith_.creature = 0;
    smith_.creature_type = 0;
    smith_.bench = game::SmithBench();
    smith_.bench.dwarf = true;
    smith_.bench.tier = rules::dwarf_tier(skill);
    ++smith_.serial;
    return true;
}

void Interaction::end_smith() {
    if (!smith_.open) return;
    smith_.open = false;
    if (s_.has_character()) drop_smith_items(game::smith_put_back(s_.character(), smith_.bench));
}

// Ohne Platz im Rucksack: zu Füßen des Schmieds (0x5FCCB0), beim Zwerg zu seinen eigenen.
void Interaction::drop_smith_items(const std::vector<game::InventoryItem>& items) {
    drop_at_creature(items, smith_.creature);
}

void Interaction::drop_at_creature(const std::vector<game::InventoryItem>& items, uint32_t creature_id) {
    if (items.empty()) return;
    std::vector<LootItem> loot;
    for (const game::InventoryItem& it : items) {
        LootItem li;
        li.type = it.type;
        li.category = it.category;
        li.level = it.values.level;
        li.made = true;
        li.values = it.values;
        li.name_key = it.name_key;
        li.socketed = it.socketed;
        loot.push_back(std::move(li));
    }
    const game::Creature* c = creature_id ? creature(creature_id) : nullptr;
    const game::Hero& h = s_.game().hero();
    drop_loot(loot, c ? c->x : h.x, c ? c->y : h.y, c ? c->floor : h.floor);
}

void Interaction::check_smith() {
    if (!smith_.open) return;
    const game::Creature* c = smith_.creature ? creature(smith_.creature) : nullptr;
    if (window_.open || (smith_.creature && (!c || c->gone || !is_smith(*c)))) end_smith();
}

}  // namespace sacred::interact
