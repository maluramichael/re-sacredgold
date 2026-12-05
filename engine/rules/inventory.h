#pragma once
// Inventar als Zellraster (Rucksack 20 x 8, zweiter Behälter 20 x 10, belegt an allen Heldenvorlagen,
// docs/module-gamedata.md). Ein Item belegt Breite x Höhe Zellen aus Weapon.pak +0x1C/+0x1D; im Raster steht
// es unter dem Index seiner oberen linken Zelle (Zeile * Breite + Spalte), wie die Behälter 0xCA/0xCB der
// Spielstände (OpenSacred docs/02-data-formats.md §9 "The inventory containers").
//
// Reine Daten und Regeln, ohne Spieldaten: die Größe gibt der Aufrufer mit (ItemFootprint).
#include <cstdint>
#include <vector>

namespace sacred::rules {

struct ItemFootprint {
    uint8_t width = 1;   // Zellen, Weapon.pak +0x1C (belegt 1..4)
    uint8_t height = 1;  // Weapon.pak +0x1D (belegt 1..5)
};

struct GridItem {
    uint32_t object_id = 0;  // Kennung des Items im Spiel (0 heißt frei)
    int x = 0, y = 0;        // obere linke Zelle
    ItemFootprint size;
};

class InventoryGrid {
public:
    static constexpr int kBackpackWidth = 20, kBackpackHeight = 8;   // 0xCA
    static constexpr int kStashWidth = 20, kStashHeight = 10;        // 0xCB

    InventoryGrid() = default;
    InventoryGrid(int width, int height);

    int width() const { return width_; }
    int height() const { return height_; }

    // Kennung in der Zelle (0 frei, auch außerhalb).
    uint32_t at(int x, int y) const;
    // Passt ein Item der Größe s mit oberer linker Zelle (x, y)? ignore: diese Kennung zählt als frei (Umsetzen).
    bool fits(int x, int y, ItemFootprint s, uint32_t ignore = 0) const;
    // Legt ab, wenn es passt.
    bool place(uint32_t object_id, int x, int y, ItemFootprint s);
    // Erster freier Platz in der Suchreihenfolge spaltenweise (Spalte 0 von oben nach unten, dann Spalte 1 ...),
    // false wenn keiner. Reihenfolge belegt an den Vorlagen: drei Tränke in Spalte 0 (Index 0, 20, 40), die
    // Fackel (1 x 2) darunter bei Index 60 (docs/module-rules.md "Inventar").
    bool find_free(ItemFootprint s, int& x, int& y) const;
    // find_free plus place.
    bool add(uint32_t object_id, ItemFootprint s, int* out_x = nullptr, int* out_y = nullptr);
    bool remove(uint32_t object_id);
    const GridItem* find(uint32_t object_id) const;

    // Index der oberen linken Zelle wie in den Spielständen.
    int index_of(int x, int y) const { return y * width_ + x; }

    const std::vector<GridItem>& items() const { return items_; }
    int free_cells() const;

private:
    int width_ = 0, height_ = 0;
    std::vector<uint32_t> cells_;  // width * height, Kennung oder 0
    std::vector<GridItem> items_;
};

}  // namespace sacred::rules
