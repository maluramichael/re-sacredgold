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
        return hero.inventory().add_item(std::move(it)) != 0;
    }
    int64_t gold() const override {
        return session_.has_character() ? session_.character().inventory().gold() : 0;
    }
    void take_gold(int64_t amount) override {
        if (!session_.has_character()) return;
        game::HeroInventory& inv = session_.character().inventory();
        if (amount >= 0)
            inv.add_gold(uint32_t(amount > 0xFFFFFFFFll ? 0xFFFFFFFFll : amount));
        else if (!inv.spend_gold(uint32_t(-amount)))
            inv.set_gold(0);
    }

private:
    game::GameSession& session_;
};

}  // namespace sacred::hud
