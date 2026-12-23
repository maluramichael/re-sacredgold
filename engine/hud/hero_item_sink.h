#pragma once
// Ablage der Interaktion (engine/interact, ItemSink) im Inventar des Helden: Gegenstände aus Kisten und vom
// Boden gehen über HeroCharacter::give_item in den Rucksack (erste freie Stelle spaltenweise), Gold und
// Goldhaufen in die Börse (docs/module-interact.md "Schnittstelle zum Inventar", docs/module-hud.md).
// Fragt die Sitzung bei jedem Aufruf nach dem Helden, damit sie schon vor dem Laden angehängt werden kann.
#include <cstdint>

#include "game/hero_character.h"
#include "game/session.h"
#include "interact/interaction.h"

namespace sacred::hud {

class HeroItemSink final : public interact::ItemSink {
public:
    explicit HeroItemSink(game::GameSession& session) : session_(session) {}

    // false ohne Helden oder ohne Platz im Rucksack: der Gegenstand bleibt liegen.
    bool take_item(const interact::LootItem& item) override {
        if (!session_.has_character()) return false;
        game::HeroCharacter& hero = session_.character();
        if (item.gold > 0) {
            hero.inventory().add_gold(uint32_t(item.gold));
            return true;
        }
        game::InventoryItem it = game::make_inventory_item(session_.data(), item.type, &item.values);
        it.name_key = item.name_key;
        it.socketed = item.socketed;
        if (into_bare_hand(hero, it)) return true;
        return hero.inventory().add_item(std::move(it)) != 0;
    }
    int64_t gold() const override { return session_.has_character() ? session_.character().inventory().gold() : 0; }
    void take_gold(int64_t amount) override {
        if (!session_.has_character()) return;
        game::HeroInventory& inv = session_.character().inventory();
        if (amount >= 0)
            inv.add_gold(uint32_t(amount > 0xFFFFFFFFll ? 0xFFFFFFFFll : amount));
        else if (!inv.spend_gold(uint32_t(-amount)))
            inv.set_gold(0);
    }

private:
    // A weapon picked up while the hero holds none goes into a hand (0x558080), as after the throw of 1013.
    static bool into_bare_hand(game::HeroCharacter& hero, const game::InventoryItem& it) {
        game::HeroInventory& inv = hero.inventory();
        if (it.category != rules::cat::Weapon) return false;
        for (const int slot : {int(rules::kLeftHand), int(rules::kRightHand)}) {
            const game::InventoryItem* held = inv.item(inv.equipped(slot));
            if (held && held->category == rules::cat::Weapon) return false;
        }
        if (game::HeroInventory::may_use(it, hero.requirements()) != game::InventoryResult::Ok) return false;
        const int slot = !inv.equipped(rules::kRightHand) && inv.slot_takes(rules::kRightHand, it)
                             ? int(rules::kRightHand)
                             : inv.slot_for(it);
        return slot >= 0 && !inv.equipped(slot) && inv.add_equipped(it, slot) != 0;
    }

    game::GameSession& session_;
};

// Throws the item on the pointer down beside the hero, towards the point (x, y) of the world. false with an empty hand.
inline bool throw_held(game::HeroInventory& inv, interact::Interaction& in, double x, double y) {
    game::InventoryItem it;
    if (!inv.held() || !inv.remove(inv.held(), &it)) return false;
    interact::LootItem li;
    li.type = it.type;
    li.category = it.category;
    li.made = true;
    li.values = it.values;
    li.name_key = it.name_key;
    li.socketed = std::move(it.socketed);
    in.throw_down(li, x, y);
    return true;
}

}  // namespace sacred::hud
