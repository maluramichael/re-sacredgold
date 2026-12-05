#pragma once
// Gegenstände am Boden (gemeinsame Struktur der Pakete combat und interact, docs/module-combat.md "Beute am
// Boden"): Beute, die eine Kreatur beim Tod fallen lässt (combat legt ab), und was der Held aufhebt (interact nimmt
// weg). Ohne Windows-Header, ohne Renderer; gezeichnet wird in engine/scene (ground_scene.h).
//
// Herkunft (OpenSacred docs/re/items.md "On the ground", dort am Code gelesen, hier übernommen, nicht selbst
// geprüft): die Beute ist ein Modell des Typs (Items.pak, Textur +0x08), kein Sprite; Goldhaufen in Maßstab 0,33;
// sie fliegt mit (10 R(-75, 75), 10 R(-75, 75), 190) und Schwerkraft -290,81 und dreht sich, ein Fehler kehrt
// die Geschwindigkeit in jedem Bild um, so dass sie nach etwa 1,31 s etwa eine Einheit neben der Leiche liegt;
// Gold und Runen stehen aufrecht; Beute verschwindet nie.
#include <cstdint>
#include <vector>

#include "gamedata/weapons.h"

namespace sacred::game {

struct GroundItem {
    enum class Kind : uint8_t { Item, Gold, Potion };

    uint32_t id = 0;             // eindeutig ab 1, vergibt GroundItems::add
    Kind kind = Kind::Item;
    uint32_t type = 0;           // Items.pak-Platz (Gold: Haufen 5132..5135, Tränke: Trankart)
    uint32_t gold = 0;           // Menge bei Gold
    int level = 0;               // Itemstufe der Erzeugung
    int quality_key = 17;        // Qualitätsschlüssel der Beute (rules::DropItem)
    ItemValues values;           // Wertesatz (Item, Trank); bei Gold leer
    double x = 0, y = 0;         // Welteinheiten
    int floor = 0;
    double heading = 0;          // Drehung um die Hochachse in Grad (nur Darstellung)
    double dropped_at = 0;       // Spielzeit des Fallens (Sekunden)
    double land_time = 1.31;     // Flugzeit bis zum Liegen (items.md: etwa 1,31 s)
    uint32_t from_creature = 0;  // Kennung der Kreatur, die es fallen ließ (0 keine)
    bool taken = false;          // aufgehoben: wird beim nächsten compact() gelöscht
};

class GroundItems {
public:
    // Legt ab und vergibt die Kennung; Rückgabe gilt bis zum nächsten add oder compact.
    GroundItem& add(GroundItem g);

    std::vector<GroundItem>& items() { return items_; }
    const std::vector<GroundItem>& items() const { return items_; }
    GroundItem* find(uint32_t id);
    // Nächster nicht aufgehobener Gegenstand der Ebene im Umkreis (Welteinheiten), nullptr wenn keiner.
    GroundItem* nearest(double x, double y, int floor, double radius);
    // Aufheben (Paket interact): markiert als aufgehoben, false wenn es ihn nicht (mehr) gibt.
    bool take(uint32_t id);
    // Löscht aufgehobene aus der Liste (Kennungen bleiben eindeutig).
    void compact();
    size_t present() const;
    void clear() { items_.clear(); }

private:
    std::vector<GroundItem> items_;
    uint32_t next_id_ = 1;
};

}  // namespace sacred::game
