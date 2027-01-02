#pragma once
// Inventar und Ausrüstung des Helden als Spielzustand (Paket hud, docs/module-hud.md "Schnittstelle des
// Inventars"). Ohne Windows-Header, ohne Spieldaten: ein Gegenstand bringt Größe, Kategorie und Werte selbst mit
// (make_inventory_item in hero_character.h legt ihn aus den Tabellen an). Darauf setzen Speichern (Meilenstein 13),
// das Öffnen von Kisten (Paket interact: add_item) und die Oberfläche (engine/hud) auf.
//
// Orte eines Gegenstands: Rucksack (Raster 20 x 8, rules::InventoryGrid), einer der 19 Ausrüstungsplätze
// (rules::EquipSlot, die Hände 12 links und 13 rechts eingeschlossen) oder der Mauszeiger ("gehalten", wie
// cMouse +0x68 des Originals, OpenSacred docs/re/inventory.md §6). Jeder Gegenstand hat eine eindeutige
// Objektkennung; Kennungen der Heldenvorlage bleiben erhalten, neue zählen von 0x10000 an.
//
// Regeln nach OpenSacred docs/re/inventory.md (dort am Code der GOG-Exe 2.28 belegt, hier übernommen):
//   - Ablegen im Raster (0x6C0150): passt der Gegenstand, liegt er dort; deckt er genau einen anderen, wird
//     getauscht (der andere kommt an den Zeiger); sonst nichts.
//   - Anlegen (0x6B6690): nur, wenn der Held den Gegenstand benutzen darf (0x54ABE0, rules::check_requirements)
//     und der Platz seine Kategorie nimmt (0x43EFC0, rules::slot_accepts); der alte kommt an den Zeiger.
//   - Rechtsklick im Raster (Ereignis 0x2C Art 1): in den ersten freien passenden Platz, sonst den ersten
//     passenden; der alte Gegenstand geht in die Zelle, die der neue frei machte (Art 3).
//   - Rechtsklick auf einen getragenen Gegenstand (Art 2): an die erste freie Stelle spaltenweise, dann ab.
//   - Hände: zweihändige Waffen (rules::two_handed) machen die linke Hand frei (eigene Festlegung, das Original
//     führt die Hände über die fünf Waffensätze der Leiste, docs/re/inventory.md §5; hier nur Satz 1).
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <vector>

#include "gamedata/weapons.h"
#include "rules/inventory.h"
#include "rules/item_rules.h"

namespace sacred::game {

// Ein Gegenstand im Besitz des Helden.
struct InventoryItem {
    uint32_t id = 0;      // Objektkennung (0: noch keine, add_item vergibt eine)
    uint32_t type = 0;    // Items.pak-Platz
    int category = 0;     // Items.pak +0x2E (rules::cat)
    int weapon_kind = 0;  // Weapon.pak +0x1E
    rules::ItemFootprint size;
    ItemValues values;                 // Wertesatz (Schaden, Anforderungen, Boni)
    std::vector<ItemValues> socketed;  // gesockelte Gegenstände
    uint32_t name_key = 0;             // 0: Name des Typs, sonst Textkennung mit Bit 31 (Vorlagen 0xC8)
};

enum class InventoryResult {
    Ok,
    NotFound,    // Kennung unbekannt oder nicht am erwarteten Ort
    HandFull,    // am Zeiger hängt schon ein Gegenstand
    HandEmpty,   // nichts am Zeiger
    NoRoom,      // kein Platz im Rucksack
    Blocked,     // Zielfläche deckt zwei oder mehr Gegenstände oder ragt hinaus
    WrongSlot,   // der Platz nimmt diese Kategorie nicht oder die Klasse hat ihn nicht
    WrongClass,  // rules::RequirementResult::WrongClass (Klassenbits, Waffenart)
    Level,       // verlangte Stufe
    Attribute,   // verlangtes Attribut
    Skill        // verlangte Fertigkeit
};
const char* inventory_result_name(InventoryResult r);

enum class ItemPlace { None, Backpack, Equipped, Held };

// Inventar für Spielstände (game/savegame.h): alles, was nicht aus der Vorlage folgt, mit Zellen und Plätzen.
struct InventorySnapshot {
    struct Placed {
        InventoryItem item;
        int x = 0, y = 0;  // obere linke Zelle im Rucksack
    };
    struct Worn {
        int slot = 0;
        InventoryItem item;
    };
    uint32_t gold = 0;
    uint32_t next_id = 0x10000;
    std::vector<Placed> backpack;
    std::vector<Worn> worn;
    bool has_held = false;
    InventoryItem held;
};

class HeroInventory {
public:
    explicit HeroInventory(int hero_class = 1);

    int hero_class() const { return hero_class_; }
    // Zählt bei jeder Änderung hoch (Ausrüstung, Rucksack, Zeiger, Gold): Werte neu rechnen, Bilder neu zeichnen.
    uint32_t revision() const { return revision_; }

    // ---- Gold (Statistikfenster, letzte Zeile; das Inventar selbst zeigt keins, docs/re/inventory.md §8) ----
    uint32_t gold() const { return gold_; }
    void set_gold(uint32_t g);
    void add_gold(uint32_t g);
    bool spend_gold(uint32_t g);

    // ---- Books ----
    // The types of the read books in the order of reading (inventory +0xC of the original), for the quest book.
    const std::vector<uint32_t>& read_books() const { return read_books_; }
    void set_read_books(std::vector<uint32_t> types) { read_books_ = std::move(types); }
    // Right click on a book in the backpack (0x54AA80, 0x5CBFC0): its type joins the list unless it is on it, and the
    // book is used up either way. false: no book of that id.
    bool read_book(uint32_t id);

    // ---- Abfragen ----
    const InventoryItem* item(uint32_t id) const;
    ItemPlace place_of(uint32_t id) const;
    const rules::InventoryGrid& backpack() const { return grid_; }
    uint32_t equipped(int slot) const;
    const std::array<uint32_t, rules::kEquipSlots>& worn() const { return worn_; }
    // Typen der getragenen Gegenstände je Platz (rules::SetIndex::count_worn, Speichern 0xC3).
    std::array<uint32_t, rules::kEquipSlots> worn_types() const;
    // Wertesätze der getragenen Gegenstände in Platzreihenfolge (rules::CharacterSheet::equipped).
    std::vector<ItemValues> worn_values() const;
    uint32_t held() const { return held_; }
    const InventoryItem* held_item() const { return item(held_); }
    // Kennung in der Zelle (0 frei).
    uint32_t at_cell(int x, int y) const { return grid_.at(x, y); }
    // Alle Gegenstände (Speichern), nach Kennung geordnet.
    const std::map<uint32_t, InventoryItem>& items() const { return items_; }

    // ---- Hinzufügen und Entfernen (Kisten, Aufheben, Händler, Laden) ----
    // Legt den Gegenstand an die erste freie Stelle spaltenweise (Modus 0 des Originals, 0x5DABA0).
    // Gibt die Kennung zurück, 0 wenn kein Platz ist (dann gehört er nicht zum Inventar).
    uint32_t add_item(InventoryItem it);
    // An eine feste Zelle (Laden eines Spielstands, Vorlage); 0 wenn sie nicht passt.
    uint32_t add_item_at(InventoryItem it, int x, int y);
    // Direkt anlegen ohne Prüfung (Vorlage, Spielstand); 0 wenn der Platz belegt ist.
    uint32_t add_equipped(InventoryItem it, int slot);
    // Nimmt den Gegenstand ganz heraus (wo immer er ist); false, wenn es ihn nicht gibt.
    bool remove(uint32_t id, InventoryItem* out = nullptr);
    // Gegenstand von außen an den Zeiger (aus dem Raster oder einem Sockel des Schmieds); 0, wenn er schon voll ist.
    uint32_t hold_item(InventoryItem it);

    // ---- Hands taken by a combat art (1018, 1019) ----
    // Puts what the hands hold aside and `instead` (the staff of 1018) into the right one, nothing without it. While
    // aside, the hand slots take and give nothing, and a saved game keeps the items as worn (the art's effect puts
    // them aside again after loading). hands_back() removes `instead` and returns them.
    void set_hands_aside(std::optional<InventoryItem> instead);
    void hands_back();
    bool hands_aside() const { return aside_.has_value(); }

    // ---- Spielstand ----
    InventorySnapshot snapshot() const;
    // Leert das Inventar und baut es aus dem Abzug auf; false (Inventar dann leer), wenn ein Gegenstand nicht
    // passt, eine Kennung doppelt ist oder ein Platz falsch ist.
    bool restore(const InventorySnapshot& s);

    // ---- Zeiger (Ziehen und Ablegen) ----
    // Nimmt einen Gegenstand aus dem Rucksack oder einem Platz an den Zeiger.
    InventoryResult pick_up(uint32_t id);
    // Legt den gehaltenen Gegenstand mit der oberen linken Zelle (x, y) ab, tauscht mit genau einem.
    InventoryResult drop_at(int x, int y);
    // Gehaltenen Gegenstand zurück an die erste freie Stelle (Fenster geschlossen); NoRoom, wenn keine.
    InventoryResult stow_held();
    // Legt den gehaltenen Gegenstand in den Platz, der alte kommt an den Zeiger.
    InventoryResult equip_held(int slot, const rules::RequirementInput& who);

    // ---- Sortieren (Knopf unter dem Rucksack, docs/re/inventory.md "The sort") ----
    // Nimmt alle Gegenstände des Rucksacks heraus, ordnet sie nach Kategorie (Reihenfolge des Originals) und darin nach
    // Fläche (große zuerst) und legt sie zeilen- oder spaltenweise neu hin. Passt etwas nicht, bleibt alles wie es war
    // (false).
    bool sort_backpack(bool by_rows);

    // ---- Rechtsklick ----
    InventoryResult equip_from_backpack(uint32_t id, const rules::RequirementInput& who);
    InventoryResult unequip_to_backpack(int slot);

    // ---- Picked up from the world (0x558080) ----
    // Puts a usable item straight on: a weapon into a hand only while both hands are empty, anything else into the
    // first slot of its kind (hands excluded) that is empty or holds a stock piece (`stock`, destroyed then).
    // false: it belongs into the backpack.
    bool equip_picked(const InventoryItem& it, const rules::RequirementInput& who,
                      const std::function<bool(uint32_t type)>& stock);

    // ---- Regeln ohne Änderung ----
    // Darf der Held den Gegenstand benutzen (Klassenbits, Waffenart, Anforderungen)?
    static InventoryResult may_use(const InventoryItem& it, const rules::RequirementInput& who);
    // Nimmt der Platz den Gegenstand (Klasse hat den Platz, Kategorie, Hand)?
    bool slot_takes(int slot, const InventoryItem& it) const;
    // Erster passender Platz für den Gegenstand: frei vor belegt, -1 wenn keiner.
    int slot_for(const InventoryItem& it) const;
    // Was beim Ablegen des gehaltenen Gegenstands an (x, y) geschähe: Ok (frei), Ok mit *swap != 0 (Tausch),
    // Blocked (zwei oder mehr, Rand).
    InventoryResult test_drop(int x, int y, uint32_t* swap = nullptr) const;

private:
    uint32_t new_id();
    void touch() { ++revision_; }
    // Kennungen, die das Rechteck (x, y, s) deckt (ohne ignore), oder {0xFFFFFFFF} wenn es hinausragt.
    std::vector<uint32_t> covered(int x, int y, rules::ItemFootprint s, uint32_t ignore) const;
    int slot_of(uint32_t id) const;
    bool hand_taken(int slot) const { return aside_ && (slot == rules::kLeftHand || slot == rules::kRightHand); }
    // Macht die linke Hand frei, wenn rechts zweihändig getragen wird (und umgekehrt); false ohne Platz.
    bool clear_other_hand(int slot, const InventoryItem& it);

    int hero_class_ = 1;
    uint32_t gold_ = 0;
    uint32_t revision_ = 0;
    uint32_t next_id_ = 0x10000;
    rules::InventoryGrid grid_{rules::InventoryGrid::kBackpackWidth, rules::InventoryGrid::kBackpackHeight};
    std::array<uint32_t, rules::kEquipSlots> worn_{};
    uint32_t held_ = 0;
    std::optional<std::array<uint32_t, 2>> aside_;  // ids of the left and right hand, in neither grid nor slot
    std::map<uint32_t, InventoryItem> items_;
    std::vector<uint32_t> read_books_;
};

}  // namespace sacred::game
