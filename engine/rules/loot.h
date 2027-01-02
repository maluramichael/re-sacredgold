#pragma once
// Gegenstandserzeugung aus wpmod.bin-Vorlagen und Beute beim Tod einer Kreatur. Nach OpenSacred docs/re/items.md
// ("The template", "The item maker", "A pass", "The quality"), spawning.md und fight.md (Adressen der GOG-Exe
// 2.28, dort "confirmed by code"); Gewichte und Schwellen aus Balance.bin. Herkunft je Schritt und was fehlt
// (Unikate, Setteile) in docs/module-rules.md "Beute".
#include <cstdint>
#include <utility>
#include <vector>

#include "gamedata/weapons.h"
#include "rules/balance.h"
#include "rules/item_sets.h"
#include "rules/random.h"
#include "rules/types.h"

namespace sacred {
struct GameData;
struct WeaponModTemplate;
}  // namespace sacred

namespace sacred::rules {

struct RequirementInput;

// Kandidaten je Kategorie für die Typwahl (0x5C7FA0): Typen unter 8191 mit Weapon.pak-Satz und Vorlage, deren
// Wort 38 nicht -1 ist, ohne 5120-5131, 5632, 5633.
struct LootCandidate {
    uint32_t type = 0;
    int min_level = 0;       // Wort 39
    int drop_quality = 0;    // Wort 40
    int required_level = 0;  // Weapon.pak +0x94
    int record_level = 0;    // Weapon.pak +0x99
    uint32_t class_bits = 0;
    bool left_out = false;  // Setteil, Bit 0x100000 oder Unikat der Vorlage 29
};

// Ein einzigartiger Gegenstand der Beute (0x55B598): Qualität 15, kein Setteil, nicht 7911-7930.
struct UniqueCandidate {
    uint32_t type = 0;
    int family = 0;          // Wort 38 seiner Vorlage
    int required_level = 0;  // nach record_values
};

class LootTables {
public:
    LootTables() = default;
    explicit LootTables(const GameData& g);

    const GameData& data() const { return *g_; }
    Balance balance() const;
    const std::vector<LootCandidate>& candidates(int category) const;
    size_t candidate_count() const;
    const std::vector<UniqueCandidate>& uniques() const { return uniques_; }
    const SetIndex& sets() const { return sets_; }

private:
    const GameData* g_ = nullptr;
    std::vector<std::vector<LootCandidate>> by_category_;  // Index Kategorie 0..63
    std::vector<UniqueCandidate> uniques_;                 // in der Reihenfolge von Weapon.pak
    SetIndex sets_;
};

// Wertesatz eines Typs ohne eigene Werte, wie der Client ihn nach dem Laden hält (0x425AEB, 0x5D3AB0): der Satz aus
// Weapon.pak mit Stufe und verlangter Stufe nach den Werten und der Skala der Vorlage; Tränke, Bücher und Gold
// behalten die Datei, Runen haben 1 und 1.
ItemValues record_values(const GameData& g, uint32_t type);

// Einzigartige und Setteile fallen nicht mit ihrem Satz, sondern angehoben (0x5C29A0, 0x5C2210): bleibt lo unter der
// Stufe l des Satzes, gilt l, sonst l + n d mit d = max(l / 2, 15); Schaden, Widerstände, A, D und die Boni wachsen
// mit, die Stufe wird neu gerechnet. Ohne Vorlage und für Runen der Satz.
ItemValues raised_item(const LootTables& t, uint32_t type, int lo, Difficulty d);

// Setteil für den Schlüssel 1 (0x55A8E7): Set und Teil gewürfelt, getragene Teile nur halb so oft; 0, wenn keins
// passt oder der Held unter 4/5 der Stufe des Teils ist.
uint32_t roll_set_piece(const LootTables& t, Random& r, int hero_class, int hero_level,
                        const std::vector<uint32_t>& worn);
// Einzigartiger für den Schlüssel 0 aus der Familie des gewählten Typs: in 30 von 100 Fällen einer der passenden;
// sonst 0.
uint32_t roll_unique(const LootTables& t, Random& r, uint32_t chosen_type, int hero_level);

// ---- Item-Erzeugung (0x5D5080) ---------------------------------------------------------------------------
struct MadeItem {
    bool made = false;   // false: Satz unverändert (keine Vorlage, Buch, Rune, Wort 38 = 29)
    int make_level = 0;  // Stufe der Erzeugung (nach Mindeststufe)
    ItemValues values;
    uint32_t name_key = 0;  // its name by quality, element and bonuses (item_name.h), 0 that of the type
};
// Erzeugt den Wertesatz eines Typs auf Stufe level: Schaden und Widerstände nach Budget f = 25 + 2,5 L und
// Wort 6/7, A und D, Dreiergruppen (Klassen, Fertigkeit), ein magischer Bonus, Sockel, Qualität, Stufe und Preis.
// key: the quality asked for, 0 (plain) to 15 (item_quality.h); every caller of the original gives its own.
// merchant: mit dem Händlerbonus auf den ersten Sockel (0x6D9F56).
MadeItem make_item(const LootTables& t, Random& r, uint32_t type, int level, Difficulty d, int key,
                   bool merchant = false);

// Typwahl der Beute (0x5C7FA0) für eine Kategorie auf Stufe level mit höchstem Qualitätsschlüssel; hero_class 0
// nimmt jede Klasse. wearer ist der Held am Rechner: in einem Teil der Fälle gewinnt, was er tragen kann. 0, wenn kein
// Typ passt. weapon_kind >= 0 lässt nur Waffen dieser Art zu (die Waffen der Füllungen); das Zittern würfelt trotzdem
// jeder Kandidat der Kategorie (0x5C81ED vor 0x5C82D7).
uint32_t choose_item_type(const LootTables& t, Random& r, int category, int level, int quality, int hero_class,
                          const RequirementInput* wearer = nullptr, int weapon_kind = -1);

// The same with every switch of the original: want_class asks for the hero's class, skip_record_levels passes over the
// levels of the record.
uint32_t pick_type(const LootTables& t, Random& r, int category, int level, int quality, int hero_class,
                   bool want_class, bool skip_record_levels, const RequirementInput* wearer, int weapon_kind = -1);

// Schaden je Art aus Vorlage und Budget (0x5D0280): Rückgabe min/max je Art.
struct DamageSplit {
    uint16_t min[kDamageKinds] = {};
    uint16_t max[kDamageKinds] = {};
};
DamageSplit roll_template_damage(Random& r, const WeaponModTemplate& t, float budget_f, Difficulty d);

// ---- Beute (0x533BA8, 0x559BF0) --------------------------------------------------------------------------
// Wer zuletzt eine Rune und wer zuletzt ein Schmuckstück gemacht hat (0xAD3FFC, 0xAD4000): dieselbe Kreatur macht
// keine zweite Rune, und statt eines zweiten Schmucks den Dolch 1712. Über Tötungen hinweg, nie gelöscht.
struct DropMemory {
    uint32_t last_rune = 0, last_jewel = 0;
};

constexpr uint32_t kVoodooDoll = 3140;  // Medusa and the giant 137 leave it, only once in the world

struct DropContext {
    uint32_t creature_type = 0;
    int creature_class = 2;
    int creature_level = 1;  // eigene Stufe (Gold, Itemstufe)
    int hero_level = 1;
    int hero_class = kSeraphim;
    std::vector<std::pair<int, int>> hero_skills;  // für den Zug nach Tragbarem (Typwahl)
    uint16_t exp_b = 0;                            // Creature.pak +0x0A
    bool boss = false, champion = false;
    Difficulty difficulty = Difficulty::Bronze;
    int luck = 0;           // Wirkung 840
    int fight_minutes = 0;  // Minuten in Kampfhaltung seit dem letzten Tod
    float alchemy = 0;
    int greed = 0;  // Zwerg, Kunst 55
    bool player_kill = true;
    uint32_t creature_id = 0;
    DropMemory* memory = nullptr;  // ohne: jede Tötung für sich
    int runes_carried = 0;         // Runen (Kategorie 28), die der Held trägt
    int art_levels = 0;            // Summe der dauerhaften Stufen seiner Kampfkünste
    uint32_t script_item = 0;      // SetDrop für den Typ: je Aufruf statt der gewürfelten Beute
    int script_chance = 0;         // in Prozent
    bool doll_exists = false;      // a kVoodooDoll lies somewhere or is carried: it comes only once
    std::vector<uint32_t> worn;    // Typen der getragenen Gegenstände (Wahl der Setteile)
};

struct DropItem {
    enum Kind { Item, Gold, Potion, Rune } kind = Item;
    uint32_t type = 0;
    int category = 0;
    int rolled_category = 0;  // gewürfelte Kategorie vor dem Rückfall auf Dolch 1712
    int quality_key = 17;
    int level = 0;
    int gold = 0;
    ItemValues values;
    uint32_t name_key = 0;  // 0: the name of the type
};

// A drop of a fixed type: a unique or a piece of a set raised to the creature's own level, others with their record.
DropItem forced_item(const LootTables& t, uint32_t type, int creature_level, Difficulty d);
// The uniques of the family of a type that a hero of this level may wear (0x55B598).
std::vector<uint32_t> uniques_like(const LootTables& t, uint32_t type, int hero_level);
// An argument of the item maker that it never reads; its rolls count for what follows (0x6D9F69, 0x5516B0).
void roll_unread_argument(Random& r);

// Die Runentypen, aus denen die Beute wählt (Tabelle der Exe 0x9565A0).
const std::vector<uint32_t>& rune_types();

// Faktor r der Runenchance (0x5598B0): x = Stufe * RunenProLevel der Klasse / (Runen / RuneInventoryFactor +
// Kunststufen); x^5 bei x > 1 oder Boss und Champion, sonst x^4 mal Gewichtung der Kreaturstufe; in 0,01 bis
// RuneChanceFactorMax, für Boss und Champion mal RunesPerBoss. Eine Rune kommt bei rand() % 1000 < r * UpgradeDrop.
float rune_factor(const Balance& b, const DropContext& c);

// Zahl der Aufrufe N und Bonus B; Aufruf mit Budget P (350, Boss/Champion * 2, Gier), je Durchgang ein Wurf
// rand() % 1000 < P, Qualitätsschlüssel, Art (Trank 180, Gold 300, Waffe 330, Rüstung 880 Promille, sonst
// Schmuck), Typwahl, Erzeugung.
std::vector<DropItem> roll_drops(const LootTables& t, Random& r, const DropContext& c);
std::vector<DropItem> kill_drops(const LootTables& t, Random& r, const DropContext& c);

// Einzelteile, auch für Tests:
// Qualitätsschlüssel 0..17 (0x5C... "One pass: quality key"): u = R(1, 10000), Summe floor(w_k m g + 0,5).
int roll_quality_key(const Balance& b, Random& r, int bonus, float weighting);
// The key of what lies in a chest (0x5D57C0): the bonus from luck and survival takes the place of the weighting, so a
// lucky hero finds more plain things there (an oddity of the original: the sum runs full before the good keys).
int roll_chest_key(const Balance& b, Random& r, int luck, int fight_minutes);
// The key the item maker wants (make_item): 16 less the key of a drop, 0 for the plain 16 and 17 and for 0 and 1.
int maker_key(int drop_key, int most = 15);
// lo: die Stufe der Kreatur auf Bronze-Maßstab (Grundlage der Itemstufe).
int drop_lo_level(int creature_level, int off_level_proz, int base_off_level);
// Stufe des Items nach Schlüssel: 2..15 R(lo, hi), 16 lo, 17 R(lo / 2, lo); lo auf Bronze-Maßstab,
// hi = floor(1,05 lo + 0,5).
int drop_item_level(Random& r, int key, int creature_level, int off_level_proz, int base_off_level);
// Trank (0x43B1A0): Zeile 5 (Heilung) in 601 von 1000, sonst R(first_row, 4) (Beute 0, Händler 2); Spalte nach
// Schwierigkeit.
uint32_t roll_potion(Random& r, Difficulty d, int first_row = 0, bool healing = false);

}  // namespace sacred::rules
