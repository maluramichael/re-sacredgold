#include "game/shared_chest_move.h"

namespace sacred::game {

const char* chest_move_name(ChestMove r) {
    switch (r) {
        case ChestMove::Ok:
            return "Ok";
        case ChestMove::NotFound:
            return "nicht gefunden";
        case ChestMove::NoRoom:
            return "kein Platz";
        case ChestMove::ChestNotWritten:
            return "Truhe nicht geschrieben";
        case ChestMove::HeroNotSaved:
            return "Spielstand nicht geschrieben";
    }
    return "?";
}

ChestMove chest_deposit(HeroInventory& inv, SharedChest& chest, uint32_t item_id, const ChestIo& io) {
    const InventoryItem* src = inv.item(item_id);
    const ItemPlace where = inv.place_of(item_id);
    if (!src || (where != ItemPlace::Backpack && where != ItemPlace::Held)) return ChestMove::NotFound;
    const uint32_t serial = chest.add(*src);
    if (!serial) return ChestMove::NoRoom;
    // 1: die Truhe zuerst. Scheitert es, ist der Rucksack unberührt und die Truhe wie vorher.
    if (!io.write_chest(chest)) {
        chest.take(serial);
        return ChestMove::ChestNotWritten;
    }
    // 2: aus dem Rucksack, 3: der Spielstand. Ein Abbruch dazwischen lässt den Gegenstand doppelt, nie verloren.
    inv.remove(item_id);
    return io.save_hero() ? ChestMove::Ok : ChestMove::HeroNotSaved;
}

ChestMove chest_withdraw(HeroInventory& inv, SharedChest& chest, uint32_t serial, const ChestIo& io) {
    const ChestItem* c = chest.find(serial);
    if (!c) return ChestMove::NotFound;
    // 1: in den Rucksack (neue Kennung des Helden). Ohne Platz bleibt alles, wie es war.
    InventoryItem it = c->item;
    it.id = 0;
    const uint32_t id = inv.add_item(std::move(it));
    if (!id) return ChestMove::NoRoom;
    // 2: der Spielstand zuerst. Scheitert er, geht der Gegenstand zurück, die Truhe wurde noch nicht angefasst.
    if (!io.save_hero()) {
        inv.remove(id);
        return ChestMove::HeroNotSaved;
    }
    // 3: erst jetzt aus der Truhe. Scheitert das Schreiben, bleibt chest.dirty() und das nächste Mal wird es erneut
    // geschrieben; bis dahin steht der Gegenstand auf der Platte doppelt.
    chest.take(serial);
    return io.write_chest(chest) ? ChestMove::Ok : ChestMove::ChestNotWritten;
}

}  // namespace sacred::game
