#pragma once
// Texte und Werte der Spieloberfläche ohne Zeichnen (Paket hud, docs/module-hud.md): Name und Tooltip eines
// Gegenstands, Zeilen des Statistikfensters. Alle Zahlen kommen aus engine/rules (compute_hero_block,
// check_requirements, sell_price, experience_for_level), die Wörter aus global.res über ihre Kennung; im
// Quelltext stehen keine Spieltexte.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "rules/item_rules.h"

namespace sacred {
struct GameData;
struct HeroCombo;
struct ItemValues;
}  // namespace sacred
namespace sacred::game {
struct InventoryItem;
class HeroCharacter;
}  // namespace sacred::game

namespace sacred::hud {

struct TipLine {
    std::string text;
    uint32_t color = 0xffffffffu;
};

// Name des Gegenstands: Namensschlüssel der Vorlage, sonst Text der Typnummer (OpenSacred docs/02 §6.2), sonst der
// Modellname aus Items.pak.
std::string item_name(const GameData& gd, const game::InventoryItem& it);
// Farbe des Namens (OpenSacred docs/re/inventory.md §9, 0x5C13C0): Setteile 0xFF15FF25, Runen nach der Klasse,
// sonst nach Qualität (Bits 16-19 von +0x04) 0..4 0xFFEFEFEF, 5..11 0xFFA0A0FF, 12..14 0xFFF0E040, 15 0xFFC19A33.
uint32_t item_name_color(const game::InventoryItem& it, bool set_piece = false);
// Zeilen der Bonusplätze (0x5C4450) und, für ein Setteil, die Teile des Sets (getragen grün, sonst rot) mit den
// Boni, die gerade wirken (item_tip_bonus.cpp).
void add_bonus_lines(const GameData& gd, const ItemValues& v, std::vector<TipLine>& out);
void add_set_lines(const GameData& gd, uint32_t type, const game::HeroCharacter& hero, std::vector<TipLine>& out);
// Verkaufspreis, wie die Zeile "Preis" ihn zeigt (0x43C350, rules::sell_price).
// The item's own worth without what sits in its sockets (record +8, 0x5D3AB0).
uint32_t item_full_worth(const GameData& gd, const game::InventoryItem& it);
uint32_t item_shown_price(const GameData& gd, const game::InventoryItem& it, int charisma, int hero_level,
                          int trading_level = 0);
// Zeilen des Tooltips (Reihenfolge nach inventory.md §9, vereinfacht): Name, falsche Klasse, Preis, Schaden bzw.
// Schutz, Stufe, A, D, Schaden je Art, Anforderungen (rot, wenn nicht erfüllt), Widerstände, Hinweis zur Benutzung.
std::vector<TipLine> item_tooltip(const GameData& gd, const game::InventoryItem& it, const game::HeroCharacter& hero,
                                  const uint32_t* price = nullptr);

// Gegenstandsvergleich im Tooltip (Karte 3346, modernes Extra, rules/item_compare.h): Zeilen unter denen des
// Tooltips, je Wert der Unterschied zum Gegenstand im Platz, in den er käme (besser grün, schlechter rot, gleich
// grau). Die Wörter der Werte kommen aus global.res wie im Tooltip, nur die Überschrift ist eigener Text.
enum class TipLanguage : uint8_t { English, German };
struct TipCompare {
    bool on = false;  // Einstellung compare_tooltip und nicht im Original-Modus (rules::compare_tooltip_active)
    TipLanguage language = TipLanguage::English;
};
// Leer, wenn es nichts zu vergleichen gibt: Vergleich aus, Gegenstand schon getragen, nicht für den Helden (falsche
// Klasse), Gegenstand ohne Platz (Tränke, Runen) oder der Platz ist frei.
std::vector<TipLine> compare_lines(const GameData& gd, const game::InventoryItem& it, const game::HeroCharacter& hero,
                                   const TipCompare& mode);
// Der Tooltip des Gegenstands (item_tooltip) mit den Zeilen des Vergleichs darunter.
std::vector<TipLine> item_tooltip_compared(const game::InventoryItem& it, const game::HeroCharacter& hero,
                                           const TipCompare& mode, const uint32_t* price = nullptr);

// Werte des Statistikfensters (OpenSacred docs/re/character.md "The window"), alle aus engine/rules.
struct StatsView {
    std::string name;
    int level = 1;
    uint32_t experience = 0;
    uint32_t next_level = 0;  // X(L), Erfahrung am Ende der Stufe
    uint32_t to_next = 0;     // X(L) - Erfahrung
    float level_share = 0;    // Anteil der Stufe (Erfahrungsbalken)
    int health = 0, max_health = 0;
    int attack = 0, defense = 0;         // abgeschnitten
    int hit_chance = 0;                  // percent against the foe killed last, 0 before the first kill
    int damage_min = 0, damage_max = 0;  // Summe der Arten, je Art gerundet
    int art_min = 0, art_max = 0;        // of the selected combat art (game/shown_damage.h)
    std::array<int, 4> art_share{};      // like damage_share
    int resist_sum = 0;                  // Summe floor(r + 0,5)
    std::array<int, 4> resist{};         // je Art gerundet
    std::array<int, 4> damage_share{};   // Alpha 0..255 der Symbole (Anteil am größten)
    uint32_t gold = 0;
    std::array<int, 6> attributes{};
    std::array<bool, 6> raised{};  // durch Gegenstände erhöht (blau)
    struct Skill {
        int id = 0, level = 0;  // mit dem Anteil der Items
        bool raised = false;    // Items erhöhen sie (blau)
        bool capped = false;    // Grundstufe an der Heldenstufe, kein Punkt mehr (rot)
    };
    std::vector<Skill> skills;
    int attribute_points = 0, skill_points = 0, skills_to_learn = 0;
};
StatsView stats_view(const game::HeroCharacter& hero);

// The lower part of the window (0x6A9F20) without its icons, all in white; also a value of 0 stands there.
struct StatsText {
    std::string text;
    float x = 0, y = 0;  // in the window; with right set, x is the right edge
    bool right = false;
};
std::vector<StatsText> stats_lower_part(const GameData& gd, const StatsView& v);

// The description of a combo (0x581550): a line per step that holds an art, "name: level"; with_time appends the
// time it takes to be ready at its regeneration's speed (mode 3, the bar's tooltip; mode 2 is the combos page).
std::vector<TipLine> combo_lines(const GameData& gd, const HeroCombo& c, bool with_time);

// Text einer global.res-Zahl (leer, wenn es ihn nicht gibt).
std::string res_text(const GameData& gd, uint32_t number);

}  // namespace sacred::hud
