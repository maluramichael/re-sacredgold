#pragma once
// Regeln für einzelne Gegenstände: Größe im Inventar, Stufe und verlangte Stufe, Wert (Preis), Kauf- und
// Verkaufspreis, Anforderungen, Ausrüstungsplätze, Sockel, Gold, Tränke. Nach OpenSacred docs/re/items.md,
// inventory.md, equipment.md, trade.md, blacksmith.md (Adressen der GOG-Exe 2.28); Herkunft je Regel in
// docs/module-rules.md.
#include <array>
#include <cstdint>
#include <vector>

#include "rules/balance.h"
#include "rules/inventory.h"
#include "rules/random.h"
#include "rules/types.h"

namespace sacred {
struct ItemValues;
struct WeaponRecord;
struct WeaponModTemplate;
struct WpmodBin;
class WeaponTable;
class ItemTable;
}  // namespace sacred

namespace sacred::rules {

// Kategorien (Items.pak +0x2E), soweit die Regeln sie unterscheiden.
namespace cat {
constexpr int Creature = 3, Weapon = 5, Armour = 6, Ring = 8, Potion = 9, Shield = 13, Book = 16, Helmet = 17,
              Boots = 18, Belt = 19, Amulet = 20, Shoulder = 21, Arms = 22, Greaves = 23, Gloves = 24, Wings = 25,
              Upgrade = 26, Rune = 28, Cannon = 33;
}

// What is worn on the body, shields and wings too (0x427AA0, 0x427CD0).
bool is_armour(int category);

// Größe im Raster (0x428D60): Typ 4007 2 x 2; sonst Weapon.pak +0x1C/+0x1D, wenn beide > 0; sonst nach Kategorie.
ItemFootprint item_footprint(uint32_t type, int category, const WeaponRecord* w);

// Vorlage aus wpmod.bin (0x42CA70): die erste, deren Wörter 0..4 (Wort 5 sagt, wie viele zählen) den Typ halten.
// Feste Typen (2000-2999, 6500-7999) folgen vorher ihrem Elterntyp, höchstens sechsmal (0x5D5080).
const WeaponModTemplate* find_template(const WpmodBin& wpmod, uint32_t type);
const WeaponModTemplate* find_template_for_item(const WpmodBin& wpmod, const WeaponTable& weapons, uint32_t type);

// Stufe aus den Werten (0x5D3AB0): D = Summe (min + max) / 2 (oder Summe max, wenn alle min 0), T = max(D +
// Widerstände, 1), mit Vorlage T = 100 T / S; x = max(T - 25, 1) 100 / 250; Stufe floor(x + 0,5), höchstens 255,
// 0 wird 1. scale_percent = Wort 6 der Vorlage (0: ohne).
int estimate_item_level(const ItemValues& v, int scale_percent);
// verlangte Stufe +0x14 = floor(max((Stufe + 9) 0,8 - 8,5, 1)).
int required_level_for(int item_level);

// Wert eines Items (0x5D3AB0) nach Schaden, Widerständen, A, D, Bonusplätzen, Qualität und Sockeln. Tränke und
// Bücher behalten den Satzpreis, Runen 1/50. Die Sonderwirkungen 840..867 mit eigenen Schlüsseln sind nicht
// nachgebaut (zählen wie "der Rest").
uint32_t item_worth(const Balance& b, const ItemValues& v, int category, Difficulty d = Difficulty::Bronze);

// 1 / 1.33 and so on: what a bonus of a harder difficulty counts.
float difficulty_divisor(Difficulty d);

// Handel (0x43C350): k = 1 - (1 + t)^-e, t = 1 / Handelsstufe (10 ohne Fertigkeit), e = -ln 0,9 / ln 1,5.
// Kauf floor((1 + k) B); Verkauf S = floor((1 - k) B), M = GoldX2Lev (10 C / (L + 9)) L^2 / 15 + GoldXLev L (s + 20),
// Preis floor(S M / (S + M)).
uint32_t buy_price(uint32_t base, int trading_level);
uint32_t sell_price(const Balance& b, uint32_t base, int trading_level, int charisma, int hero_level);

// Anforderungen (0x54ABE0): Klassenbits (keins oder alle: jeder; Bit 6: keiner), Stufe +0x14, Stärke +0x15,
// Geschick +0x16, Charisma +0x17, Ausdauer +0x18, Fertigkeit +0x1A mindestens +0x1B.
struct RequirementInput {
    int hero_class = kSeraphim;
    int level = 1;
    std::array<int, kAttributes> attributes{};
    std::vector<std::pair<int, int>> skills;  // (id, Stufe)
};
enum class RequirementResult { Ok, WrongClass, Level, Attribute, Skill };
RequirementResult check_requirements(const ItemValues& v, const RequirementInput& in);

// ---- Ausrüstung (0x43EFC0, Tabelle inventory.md §4) ----------------------------------------------------------
enum EquipSlot : int {
    kHelmet = 0,
    kArmour = 1,
    kBelt = 2,
    kBoots = 3,
    kGloves = 4,
    kArms = 5,
    kAmulet1 = 6,
    kAmulet2 = 7,
    kRing1 = 8,
    kRing2 = 9,
    kRing3 = 10,
    kRing4 = 11,
    kLeftHand = 12,
    kRightHand = 13,
    kCannon = 14,
    kShoulder = 15,
    kGreaves = 16,
    kWings = 17,
    kHorse = 18
};
constexpr int kEquipSlots = 19;
// Hat die Klasse diesen Platz (Fenster der Ausrüstung)?
bool class_has_slot(int hero_class, int slot);
// Nimmt der Platz ein Item der Kategorie (Hände: Schild und Waffenarten 12, 14 und Fackeln links)?
bool slot_accepts(int slot, int category, uint32_t type, int weapon_kind);
// Erster freier passender Platz der Klasse, -1 wenn keiner (Aufheben in einen Platz).
int first_free_slot(int hero_class, const std::array<uint32_t, kEquipSlots>& worn, int category, uint32_t type,
                    int weapon_kind);
// Hände nach Waffenart (0x5CEC00): 1 links, 2 rechts, 3 beide möglich; zweihändig (0x5CECD0).
int weapon_hands(int weapon_kind, uint32_t type);
bool two_handed(int weapon_kind, uint32_t type);
// Klassengrenzen der Waffen: Zwerg nicht 4, 7, 12; Dämon nicht 7; Art 3 nur Gladiator und Zwerg; 1800-1804 niemand.
bool class_may_wield(int hero_class, int weapon_kind, uint32_t type);

// ---- Sockel (in 0x5D2E40) ---------------------------------------------------------------------------------
// rand() % 1000 < SlotFeasibility (+ Händlerbonus) gibt einen Sockel, dann bis max_sockets - 1 weitere mit
// SlotFeasibility2; Art je Sockel t + floor((rand() % 251) / 100) in 1..3, t 0 Bronze, 1 Silber, 2 ab Gold.
// Ringe und Amulette würfeln mit, bekommen aber keinen; Bücher würfeln nicht.
std::vector<int> roll_sockets(const Balance& b, Random& r, int max_sockets, int category, Difficulty d,
                              bool merchant = false);
// Höchste Sockelzahl der Familie (Wort 38 unteres Byte) aus Tabelle 1 von Balance.bin (erste Zeile, dritter Wert).
int family_max_sockets(const Balance& b, int family);

// ---- Gold --------------------------------------------------------------------------------------------------
// Menge g = a + floor((L - 1)(b - a) / 100) mit GoldProLevel a, b; dann g - floor(g / 6) + rand() % (floor(g / 3) + 1).
int gold_amount(const Balance& b, Random& r, int creature_level);
// Haufen vor der Menge: 5132; über Stufe 4 in 1 von 13 5133, davon über 9 in 1 von 7 5134, davon über 19 in 1 von 4
// 5135 (Würfe rand() % n == 0 vermutet).
uint32_t gold_pile_type(Random& r, int creature_level);

// ---- Tränke ------------------------------------------------------------------------------------------------
// Heilung in Prozent des Höchstlebens: HealingPotion (120, 200, 300 je Größe) / PotionDiv, höchstens 100.
enum class PotionSize { Small = 0, Medium = 1, Large = 2 };
int healing_percent(const Balance& b, PotionSize s, Difficulty d);
// Größe eines Heiltranks nach Typ: 5056/5171 klein, 5057/5145 mittel, 5058/5140/3999 groß; sonst -1.
int healing_potion_size(uint32_t type);
// The yellow potions that fill the combos (0x5CAA60: event 10).
bool is_combo_potion(uint32_t type);
// Gürtelart (inventory.md "Belt"): 1 rot (Heilung), 2 lila, 3 blau, 4 grün, 5 gelb; 0 kein Trank.
int belt_kind(uint32_t type);
// Heilt einen Trank: neues Leben (nur unter Max, sonst unverändert und nicht verbraucht).
int drink_healing(const Balance& b, PotionSize s, Difficulty d, int health, int max_health, bool* used = nullptr);

}  // namespace sacred::rules
