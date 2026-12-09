#pragma once
// Gemeinsame Truhe aller Helden (modernes Extra der Engine, Karte 3349, nie im Original-Modus): eine eigene Datei
// neben der sacred.ini (shared_chest.rsc), die jeder Held des Kontos öffnen kann. Kein Format des Originals; das
// Original kennt nur die Truhe eines Helden. Ohne Fenster und ohne Spielsitzung, getestet in
// tests/test_shared_chest.cpp; das Verschieben zwischen Rucksack und Truhe steht in game/shared_chest_move.h, das
// Fenster in hud/shared_chest_window.h.
//
// Format der Datei (eigene Festlegung, little-endian, game/save_io.h): "RSCH", u32 Version 1, u32 Breite, u32 Höhe,
// u32 nächste Seriennummer, u32 Zahl der Gegenstände, je Gegenstand u32 Seriennummer, i32 x, i32 y (obere linke
// Zelle) und der Gegenstand wie im Spielstand (write_item, mit Kennung 0); zuletzt u32 CRC-32 (save_crc32) über alles
// davor. Das Raster ist 20 x 8 Zellen wie der Rucksack (rules::InventoryGrid::kBackpack*), so passt das Fenster über
// den Rucksack und ein Gegenstand belegt Breite x Höhe Zellen wie dort.
//
// Seriennummer: jeder eingelegte Gegenstand bekommt beim Einlegen die nächste Nummer der Datei und behält sie, bis er
// entnommen wird; die Nummern werden nie wiederverwendet. Die Kennung des Gegenstands im Rucksack (InventoryItem::id)
// gehört dem Helden und zählt hier nicht: bei der Entnahme vergibt der Rucksack eine neue.
//
// Schreiben ist atomar: erst eine Hilfsdatei, dann umbenennen, wie SaveStore::write. Eine beschädigte Datei wird nie
// überschrieben, sondern zur Seite gelegt (.defekt) und als leere Truhe weitergemacht.
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "game/hero_inventory.h"
#include "rules/inventory.h"

namespace sacred::game {

constexpr int kChestWidth = rules::InventoryGrid::kBackpackWidth;
constexpr int kChestHeight = rules::InventoryGrid::kBackpackHeight;
constexpr const char* kChestFileName = "shared_chest.rsc";

// Gilt die gemeinsame Truhe in diesem Lauf? Nie im Original-Modus, nie unter dem Autopiloten (der keine sacred.ini
// liest), nie als Gast im Mehrspieler (die Welt gehört dem Gastgeber).
struct ChestGate {
    bool original_mode = false;
    bool autopilot = false;
    bool multiplayer_guest = false;
};
bool shared_chest_active(bool setting, const ChestGate& where);

struct ChestItem {
    uint32_t serial = 0;
    int x = 0, y = 0;
    InventoryItem item;
};

class SharedChest {
public:
    SharedChest();

    const std::vector<ChestItem>& items() const { return items_; }
    const ChestItem* find(uint32_t serial) const;
    // Seriennummer in der Zelle, 0 frei.
    uint32_t at_cell(int x, int y) const { return grid_.at(x, y); }
    const rules::InventoryGrid& grid() const { return grid_; }
    bool has_room(const InventoryItem& it) const;
    // Ändert sich bei jeder Änderung des Inhalts; true bis save() gelungen ist (das Fenster versucht es dann wieder).
    bool dirty() const { return dirty_; }
    uint32_t next_serial() const { return next_serial_; }

    // Legt den Gegenstand an die erste freie Stelle spaltenweise und gibt die Seriennummer zurück, 0 ohne Platz.
    uint32_t add(InventoryItem it);
    // Nimmt den Gegenstand heraus; false, wenn es die Nummer nicht gibt.
    bool take(uint32_t serial, InventoryItem* out = nullptr);

    // Aufbau der Datei.
    std::vector<uint8_t> encode() const;
    // false mit deutscher Meldung in *error; der Inhalt bleibt dann unverändert.
    bool decode(ByteView data, std::string* error);

    // Liest die Datei. Fehlt sie, ist die Truhe leer (true). Ist sie nicht lesbar (abgeschnitten, Prüfsumme, falsche
    // Version), wird sie nach <pfad>.defekt umbenannt, die Truhe ist leer, *error sagt warum und das Ergebnis ist
    // false. Der Inhalt der Datei geht dabei nie verloren.
    bool load(const std::string& path, std::string* error);
    // Schreibt die Datei atomar; true: sie steht, dirty() ist dann false.
    bool save(const std::string& path);

private:
    std::vector<ChestItem> items_;
    rules::InventoryGrid grid_{kChestWidth, kChestHeight};
    uint32_t next_serial_ = 1;
    bool dirty_ = false;
};

// Ort der Datei: im Ordner der sacred.ini (ini_path), dessen Name der Aufrufer kennt.
std::string shared_chest_path(const std::string& ini_path);

}  // namespace sacred::game
