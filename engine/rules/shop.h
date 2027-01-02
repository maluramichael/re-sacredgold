#pragma once
// Sortiment der Händler (docs/module-rules.md "Händler"): drei Seiten zu 16 x 9 Zellen, Füllung, Ausdünnen beim
// Wiederkommen, Heiltränke und die Rücknahme verkaufter Gegenstände. Nach der GOG-Exe 2.28: Füllung 0x6DA320,
// Hinzufügen 0x6D9DE0, Leeren und Ausdünnen 0x6D9B90, Tränke 0x6DA110, Ereignisse der Seite 0x6DAD90,
// Kategorienlisten 0x6DC747, Gewichte 0x890B60. Ohne Spielzustand und Zeichnen; Gold und Rucksack führt
// game/trade.h.
//
// Ein Sortiment gilt für alle Händler: es sind die Waren des zuletzt angesprochenen. Ein anderer Händler bekommt
// neue Ware, derselbe findet sie wieder, manchmal ausgedünnt und nachgefüllt.
#include <cstdint>
#include <utility>
#include <vector>

#include "gamedata/weapons.h"
#include "rules/inventory.h"
#include "rules/loot.h"
#include "rules/random.h"
#include "rules/types.h"

namespace sacred::rules {

constexpr int kShopWidth = 16, kShopHeight = 9;  // Raster jeder Seite (0x6DB988, 0x6DB991)
constexpr int kShopPages = 3;                    // Waffen, Rüstungen, Verschiedenes
constexpr int kSkillTrading = 21;                // Fertigkeit Handel (0x6DA46D)

struct ShopCategory {
    int category = 0;
    int weight = 0;  // Tabelle 0x890B60
};
// Kategorien einer Seite in der Reihenfolge der Exe; Mehrfachnennungen zählen mit ihrem Gewicht jedes Mal.
const std::vector<ShopCategory>& shop_categories(int page);
// Seite, auf die ein verkaufter Gegenstand kommt (Ereignis 7), -1: keine, er verschwindet. Runen und die
// Kategorien 7 und 15 nimmt die dritte Seite zusätzlich (0x6DB4A5).
int shop_page_of(int category);

struct ShopItem {
    uint32_t id = 0;  // eindeutig im Sortiment
    uint32_t type = 0;
    int category = 0;
    uint32_t name_key = 0;
    ItemValues values;
    std::vector<ItemValues> socketed;
};

struct ShopPage {
    InventoryGrid grid{kShopWidth, kShopHeight};
    std::vector<ShopItem> items;

    const ShopItem* find(uint32_t id) const;
    const ShopItem* at(int x, int y) const;
};

// Was die Füllung vom Helden braucht.
struct ShopHero {
    int hero_class = kSeraphim;
    int level = 1;
    std::vector<std::pair<int, int>> skills;  // (Fertigkeit, Stufe) ohne Anteil der Gegenstände
    Difficulty difficulty = Difficulty::Bronze;

    int skill(int id) const;
};

// Qualitätsschlüssel der Füllung nach der Handelsfertigkeit (0x6DA466): x = 10,5 s / (L + 1), kleinster
// floor((x + 2) / 4), größter floor(min(x, 10) + 2), der kleinste bleibt unter dem größten.
std::pair<int, int> shop_quality_keys(int trading, int hero_level);

class ShopStock {
public:
    uint64_t merchant() const { return merchant_; }
    int merchant_level() const { return level_; }
    uint32_t next_id() const { return next_id_; }
    const ShopPage& page(int i) const { return pages_[i]; }

    // Der Held spricht den Händler an (Ereignis 0x2E, Art 8). key: bleibt je Händler gleich, nie 0.
    void visit(uint64_t key, int merchant_level, const LootTables& tables, Random& r, const ShopHero& hero);

    // Legt an die erste freie Stelle spaltenweise; 0 ohne Platz, sonst die neue Kennung.
    uint32_t add(int page, ShopItem item, const LootTables& tables);
    // Nimmt den Gegenstand heraus; false, wenn es ihn dort nicht gibt.
    bool remove(int page, uint32_t id, ShopItem* out = nullptr);

    // Eine Füllung mit `tries` Versuchen (0: gewürfelt nach der Händlerstufe), auch für Tests.
    void fill(int page, int tries, const LootTables& tables, Random& r, const ShopHero& hero);

    // ---- Spielstand ----
    void clear();
    void restore_visit(uint64_t key, int merchant_level) {
        merchant_ = key;
        level_ = merchant_level;
    }
    // An die gespeicherte Zelle; false, wenn sie nicht passt.
    bool restore_item(int page, ShopItem item, int x, int y, const LootTables& tables);

private:
    // Gegenstand eines Typs wie 0x6D9DE0 anlegen; true nur, wenn der Itemmacher ihn gemacht hat (sonst zählt der
    // Versuch als vergeblich, auch wenn der Gegenstand liegt).
    bool stock(int page, uint32_t type, const LootTables& tables, Random& r, const ShopHero& hero, int key);
    void best_weapon(int page, const LootTables& tables, Random& r, const ShopHero& hero, std::pair<int, int> keys);
    int thin(int page, Random& r);
    void potions(int page, const LootTables& tables, Random& r, const ShopHero& hero);

    ShopPage pages_[kShopPages];
    uint64_t merchant_ = 0;
    int level_ = 1;
    uint32_t next_id_ = 1;
};

}  // namespace sacred::rules
