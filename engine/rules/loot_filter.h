#pragma once
// Lootfilter für die Namensschilder liegender Gegenstände (Karte 3348, modernes Extra, nie im Original-Modus):
// ungewollte Beute wird am Boden abgedunkelt oder ausgeblendet. Reine Regeln ohne Fenster und ohne Spieldaten:
// Eingabe sind Klasse, Stufe und Wert des Gegenstands, Ausgabe ist die Anzeige des Schilds.
//
// Der Filter betrifft nur die Anzeige des Namens. Aufheben per Klick, Autoaufheben, Beute und das Verhalten der Welt
// kennen ihn nicht; ein verstecktes Schild bleibt Trefferfläche, und die Taste loot_key zeigt alle Namen.
//
// Regeln (sacred.ini, siehe ui/settings.h): loot_filter (off|dim|hide), loot_min_quality, loot_hide_types,
// loot_min_value. Ungewollt ist ein Gegenstand, wenn eine der Regeln ihn trifft. Nie gefiltert werden Gold, Einzig-
// artige, Setteile und Gegenstände von Quests (eigene Festlegung, wie die Karte es verlangt).
//
// Stufen (eigene Festlegung): wie der Name im Tooltip gefärbt wird (hud::item_name_color), also Setteil, Qualität
// 15 (einzigartig), 12 bis 14 (selten), 5 bis 11 (magisch), sonst normal. Dazu gilt ein Gegenstand mit gefülltem
// Bonusplatz mindestens als magisch: der Qualitätsdurchgang des Originals ist nicht nachgebaut (docs/module-rules.md),
// die Gegenstände der Beute tragen deshalb Boni, aber Qualität 0. Der Tooltip färbt solche Gegenstände weiß.
#include <cstdint>
#include <string>

namespace sacred {
struct ItemValues;
}

namespace sacred::rules {

enum class LootMode : uint8_t { Off, Dim, Hide };
enum class LootTier : uint8_t { Normal, Magic, Rare, Unique, Set };
enum class LootShow : uint8_t { Normal, Dim, Hidden };

// Typklassen für loot_hide_types, nach der Kategorie des Gegenstands (Items.pak +0x2E, rules/item_rules.h cat::).
enum class LootClass : uint8_t {
    Weapon,
    Shield,
    Armour,
    Helmet,
    Boots,
    Belt,
    Shoulder,
    Arms,
    Greaves,
    Gloves,
    Wings,
    Ring,
    Amulet,
    Potion,
    Book,
    Rune,
    Upgrade,
    Other,
    Count
};

constexpr uint32_t loot_class_bit(LootClass c) {
    return 1u << unsigned(c);
}

// Die Regeln, wie sie in der Einstellungsdatei stehen.
struct LootFilterConfig {
    LootMode mode = LootMode::Off;
    LootTier min_quality = LootTier::Magic;  // unter dieser Stufe ungewollt (Vorgabe: Weißes ist es)
    uint32_t hide_types = 0;                 // Bits von loot_class_bit
    uint32_t min_value = 0;                  // Gold; darunter ungewollt, 0: keine Regel
    bool operator==(const LootFilterConfig& o) const {
        return mode == o.mode && min_quality == o.min_quality && hide_types == o.hide_types && min_value == o.min_value;
    }
    bool operator!=(const LootFilterConfig& o) const { return !(*this == o); }
};

// Was der Filter über einen Gegenstand wissen muss.
struct LootItemInfo {
    LootClass cls = LootClass::Other;
    LootTier tier = LootTier::Normal;
    uint32_t worth = 0;
    bool gold = false;
    bool quest = false;  // von einem Skript gelegt oder Questgegenstand: nie gefiltert
};

// Wirkt der Filter in diesem Bild? Aus den Regeln, dem Original-Modus und der gehaltenen Taste (alle Namen zeigen).
struct LootFilterState {
    LootFilterConfig config;
    bool original_mode = false;
    bool reveal = false;
};

class LootFilter {
public:
    LootFilter() = default;
    explicit LootFilter(const LootFilterState& s) : state_(s) {}
    // Filtert der Filter überhaupt (Modus nicht aus, kein Original-Modus, Taste nicht gehalten)?
    bool active() const;
    // Braucht der Filter den Wert des Gegenstands (loot_min_value > 0)?
    bool needs_worth() const { return active() && state_.config.min_value > 0; }
    LootShow decide(const LootItemInfo& item) const;

private:
    LootFilterState state_;
};

// Klasse einer Kategorie (Items.pak +0x2E).
LootClass loot_class_of(int category);
// Stufe aus den Werten; set_piece: der Typ gehört zu einem Set.
LootTier loot_tier_of(const ItemValues& v, bool set_piece);

// Namen der Einstellungsdatei. parse_*: false und out bleibt, wenn der Text nicht passt (Groß- und Kleinschreibung
// egal). Die Liste der Klassen trennt mit Komma, Leerzeichen oder Semikolon; "gold" ist erlaubt und ohne Wirkung
// (Gold wird nie gefiltert), "none" und der leere Text sind die leere Liste; ein unbekannter Name verwirft alles.
const char* loot_mode_name(LootMode m);
const char* loot_tier_name(LootTier t);
const char* loot_class_name(LootClass c);
bool parse_loot_mode(const std::string& text, LootMode* out);
bool parse_loot_tier(const std::string& text, LootTier* out);
bool parse_loot_classes(const std::string& text, uint32_t* mask);
std::string format_loot_classes(uint32_t mask);  // "none" für die leere Liste

}  // namespace sacred::rules
