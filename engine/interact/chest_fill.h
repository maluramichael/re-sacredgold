#pragma once
// Inhalt der Behälter (Truhen, Fässer, Vasen, Särge ...) aus den FillChest-Datensätzen ihrer Take:-Funktion
// (Paket interact, docs/module-interact.md). Reine Rechnung mit eigenem Zufall, ohne Windows-Header.
//
// Herkunft: OpenSacred docs/re/containers.md "The contents (FillChest)" (0x4A02A0, dort am Code der GOG-Exe
// gelesen und im laufenden Original gesehen), übernommen, kein Code:
//   - Operanden: 02 Typ T (mehrere möglich), 53 Wert v (v + R(0, v/10 + 1)), 57 Zahl zufälliger Gegenstände,
//     86 Zahl der Bücher, 9E Schlüssel 15; 01 nennt den Behälter, sonst gilt der der laufenden Funktion.
//   - B = die acht Zahlen von BalanceSpawnItem (107), sonst 25, 45, 30, 10, 50, 50, 50, 50.
//   - Ohne Wert, Bücher und T ist v = Heldenstufe * 800. Mit v > 0: R(0, 100) <= B[0] gibt nichts; sonst
//     Gegenstände, solange R(0, 100) >= B[1], jeder von einer Kategorie nach R(0, 100) (Waffen unter B[4],
//     sonst Rüstungsteile unter B[5], sonst Runen unter B[6], sonst Schmuck unter B[7], sonst neu), auf der
//     Heldenstufe (1 oder 2 höher, wenn R(0, 100) < B[3]), sein Preis + 8 geht vom Wert ab, bei v <= 0 endet der
//     Lauf ohne Gold; am Ende Gold: g = a + (b - a) * L / 100 aus GoldProLevel (20, 2.000), Menge
//     R(g/2, g + g/2), Haufen 5132 (v < 10.000), 5133 (< 100.000), 5134 (< 1.000.000), sonst 5135.
//   - 86: je Buch 4100 + R(0, 202), in 1 von 3 Fällen 4613 + R(0, 26), in 1 von 91 5150 + R(0, 10).
//   - Jedes T wird erzeugt; ein Goldhaufen als T bringt seinen Preis als Menge.
//   - Zufall: der Zufall wird mit Heldentyp + Heldenkennung + Erfahrung + x + y + Kennung des Behälters gesät,
//     so gibt derselbe Behälter demselben Helden dasselbe, bis sich seine Erfahrung ändert.
// Vermutet (eigene Festlegung): jede Kategorieprüfung würfelt neu (mit B[5] = B[4] = 40 gäbe ein einziger Wurf
// nie Rüstung); die Typwahl nimmt unter den Beute-Kandidaten der Kategorie (rules::LootTables) einen mit
// Mindeststufe bis zur Stufe, gleichverteilt; die Erzeugung über rules::make_item auf der Heldenstufe statt des
// Erzeugers der Behälter (0x5D57C0: sein Schlüssel gilt, seine Sektorgrenzen fehlen); Runen werden für Helden über
// Stufe 2 nicht ersetzt; Schreine und Gräber erwecken keine Kreatur (Kampfpaket); die Kategorien der 57-Gegenstände
// (Tabelle 0x890B60, nicht gelesen) wie der Lauf.
#include <cstdint>
#include <vector>

#include "gamedata/weapons.h"
#include "rules/loot.h"
#include "rules/random.h"
#include "script/netscript.h"

namespace sacred::interact {

struct FillOrder {
    std::vector<uint32_t> types;  // 02
    bool has_value = false;
    int value = 0;         // 53, schon mit R(0, v/10 + 1)
    int random_items = 0;  // 57
    int books = 0;         // 86
    bool key15 = false;    // 9E
};

struct SpawnItemBalance {
    int b[8] = {25, 45, 30, 10, 50, 50, 50, 50};  // Vorgabe 0x4614CB
};

struct ChestContext {
    int hero_class = 1;
    int hero_level = 1;
    uint32_t hero_id = 1;
    int64_t hero_experience = 0;
    double x = 0, y = 0;  // Lage des Behälters in Welteinheiten
    uint32_t chest_id = 0;
    rules::Difficulty difficulty = rules::Difficulty::Bronze;
    int luck = 0;           // effect 840
    int fight_minutes = 0;  // in combat stance since the last death
};

// Ein Gegenstand des Behälters (auch Gold).
struct LootItem {
    uint32_t type = 0;
    int category = 0;
    int gold = 0;  // > 0: Goldhaufen mit dieser Menge
    int level = 0;
    bool made = false;  // über die Vorlage erzeugt
    ItemValues values;
    uint32_t name_key = 0;  // 0: the name of the type
    // Only of items from a saved game of the original: the values of what sits in the sockets.
    std::vector<ItemValues> socketed;
};

// Liest die Operanden eines FillChest-Datensatzes (78) in order; r würfelt den Zuschlag des Werts.
void read_fill_record(const script::Record& rec, rules::Random& r, FillOrder& order);
// Seed wie das Original (Summe, siehe Kopf).
uint32_t chest_seed(const ChestContext& c);
// Inhalt aus einem FillChest-Datensatz.
std::vector<LootItem> fill_chest(const rules::LootTables& t, rules::Random& r, const FillOrder& o,
                                 const SpawnItemBalance& b, const ChestContext& c);
// Ein Gegenstand eines Typs auf einer Stufe (auch für Skriptgeschenke); key as in rules::make_item.
LootItem make_loot_item(const rules::LootTables& t, rules::Random& r, uint32_t type, int level, rules::Difficulty d,
                        int key);
bool is_gold_type(uint32_t type);

}  // namespace sacred::interact
