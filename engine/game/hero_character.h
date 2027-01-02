#pragma once
// Der Held als Figur mit Werten (Paket hud, docs/module-hud.md): Charakterbogen aus seiner Vorlage
// (Templates/Hero0*.ptx, rules::sheet_from_template), Inventar und Ausrüstung (hero_inventory.h), Leben,
// Erfahrung, Kampfkünste. Die Werte rechnet engine/rules (compute_hero_block); ändert sich die Ausrüstung, rechnet
// refresh() neu und behält das Leben (beim Verteilen von Punkten behält das Original das Leben, OpenSacred
// docs/re/character.md "Spending the points"; beim Stufenaufstieg wird es voll, docs/module-rules.md).
// Ohne Windows-Header. Die Spielsitzung hält eine Instanz (GameSession::character()).
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "game/hero_inventory.h"
#include "game/hero_potions.h"
#include "gamedata/hero_template.h"
#include "rules/character.h"
#include "rules/horses.h"

namespace sacred {
struct GameData;
}

namespace sacred::game {

// Kunstplätze der Leiste rechts (game/arts.h): welche Kunst auf welchem Platz liegt und welcher gewählt ist.
// 0 leer. min_slots > 0 zeigt mehr Plätze, als die Stufe gibt (-cheat-arts).
// The Vampiress has a row for each form and one selected slot for both (inventory +0xC90 and +0xD5A); the change of
// form picks the row (0x5D9240). ids is the row shown now, other the row of the other form.
struct ArtBar {
    uint16_t ids[5] = {};
    uint16_t other[5] = {};
    bool night = false;  // ids is the night row
    int selected = 0;
    int min_slots = 0;
    uint16_t keys[6] = {};  // the arts bound to F1 to F6 on the arts page (0x580D00), 0 none

    void show(bool night_row) {
        if (night_row == night) return;
        std::swap(ids, other);
        night = night_row;
    }
    using Row = uint16_t[5];
    const Row& row(bool night_row) const {
        if (night_row == night) return ids;
        return other;
    }
};

// Was laufende Kampfkünste auf die Werte des Helden legen (Wirkungen 1, 2, 7 bis 10, 28; OpenSacred
// docs/re/arts.md "The objects' actions"). Gehört nicht zum Spielstand.
struct HeroBoost {
    float attack = 0, defense = 0;  // zum Faktor auf A und D
    float resist[4] = {};           // zu den Widerständen
    float damage[4] = {};           // added to the damage factor of a kind (effects 3 to 6: 1047, 1097 to 1100, 63)
    float fire_flat = 0;            // effect 59: added to the fire damage's least and most (63)
    float convert = 0;              // effect 53: the share of the physical damage turned into the kind below
    int convert_to = 0;             // 1 fire, 2 magic, 3 poison (0 none)
    float speed = 0;                // share on attack speed, cast speed and pace
    int attack_speed_add = 0;       // points on the attack speed, the Dwarf's frenzy (1082, 0x584FFC)
    bool night = false;             // Nachtform der Vampirin (Wirkung 22): Grundwerte des Typs 7 (0x557977)
    bool operator==(const HeroBoost& o) const;
};

// Gegenstand eines Typs aus den Tabellen: Kategorie (Items.pak +0x2E), Waffenart (Weapon.pak +0x1E), Größe im
// Raster (rules::item_footprint, 0x428D60), Werte aus values oder dem Weapon.pak-Satz des Typs. id bleibt 0.
InventoryItem make_inventory_item(const GameData& gd, uint32_t type, const ItemValues* values = nullptr);

// Eingabe der Kampfwerte aus Bogen und Inventar: dazu das, was in den Händen ist (Waffenfertigkeit, Fern- und
// Schildkampf).
rules::HeroInput hero_input_with_hands(const rules::CharacterSheet& sheet, const HeroInventory& inv);

class HeroCharacter {
public:
    // Aus der Vorlage der Klasse: Rucksack und Ausrüstung mit den Objektkennungen der Vorlage, kein Gold (neues Spiel).
    // Wirft std::runtime_error, wenn es keine Vorlage oder keinen Creature.pak-Satz der Klasse gibt.
    HeroCharacter(const GameData& gd, uint32_t hero_class, std::string name = std::string());
    // Aus einer Heldendatei (save/heroNN.pax, gamedata/hero_save.h): Stufe, Erfahrung, Gold, Punkte, Fertigkeiten,
    // Kampfkünste, Ausrüstung und Rucksack der Datei. Die Waffen der übrigen Waffensätze liegen im Rucksack, weil die
    // Engine nur einen Satz führt (docs/abweichungen.md). Wirft ohne Creature.pak-Satz der Klasse.
    HeroCharacter(const GameData& gd, const HeroTemplate& saved, std::string name);

    const GameData& data() const { return gd_; }
    const std::string& name() const { return name_; }
    int hero_class() const { return sheet_.hero_class; }
    int level() const { return sheet_.level; }
    uint32_t experience() const { return sheet_.experience; }
    int health() const { return health_; }
    int max_health() const { return block_.max_health; }
    const std::vector<HeroArt>& arts() const { return arts_; }
    // Kampfkünste für game::HeroArts: Zeiten, Restzeiten, gelernte Stufen.
    std::vector<HeroArt>& mutable_arts() { return arts_; }
    // Eine Kunst dazu (kind 1 Zauber, 2 Waffenkunst); hat er sie schon, bleibt sie, wie sie ist.
    void learn_art(uint32_t kind, uint16_t id, uint8_t level);
    const HeroCombos& combos() const { return combos_; }
    HeroCombos& mutable_combos() { return combos_; }
    // A yellow potion (0x562470 with a time below 0): every combo is ready.
    void refill_combos();
    HeroPotions& potions() { return potions_; }
    const HeroPotions& potions() const { return potions_; }
    ArtBar& art_bar() { return art_bar_; }
    const ArtBar& art_bar() const { return art_bar_; }
    // Rune aus dem Rucksack lesen (rules/runes.h): lernt oder hebt ihre Kunst und verbraucht sie; false, wenn der
    // Held sie nicht benutzen darf (sie bleibt dann).
    bool read_rune(uint32_t item_id);
    // Getragene Teile je Set; die Boni der Sets wachsen mit der Schwierigkeit (setzt die Sitzung).
    const std::unordered_map<int, int>& set_counts() const { return set_counts_; }
    rules::Difficulty difficulty() const { return difficulty_; }
    void set_difficulty(rules::Difficulty d);
    // Im Sattel (game/horses.h): Reitfaktor auf A und Lebensanteil des Pferdes; rechnet neu, das Leben bleibt.
    void set_rider(const rules::RiderBonus& r);
    const rules::RiderBonus& rider() const { return rider_; }
    // Werte laufender Künste; rechnet die Kampfwerte neu, wenn sie sich ändern.
    void set_boost(const HeroBoost& b);
    const HeroBoost& boost() const { return boost_; }
    int attribute_points() const { return attribute_points_; }
    int skill_points() const { return skill_points_; }
    int skills_to_learn() const { return skills_to_learn_; }
    // From the file of an original hero: he does not come back after his death (0x541073). A new hero never is.
    bool hardcore() const { return hardcore_; }
    // Dead for good: his items and potions are out of reach (0x6B6B4D, 0x6C01E7, 0x6E1E0C).
    bool fallen() const { return hardcore_ && health_ <= 0; }
    bool has_points() const { return attribute_points_ > 0 || skill_points_ > 0 || skills_to_learn_ > 0; }

    // Punkte verteilen (0x6A6110); false, wenn es nicht geht. Die Werte werden neu gerechnet, das Leben bleibt.
    bool spend_attribute(int attribute);  // 0x580E90: ein freier Attributpunkt
    // Platz mit Fertigkeit, ein freier Punkt und Grundstufe unter der Heldenstufe (0x6A63AF, 0x5824A0).
    bool can_raise_skill(int slot) const;
    bool raise_skill(int slot);
    std::vector<int> learnable_skills() const;  // leer ohne offene Wahl oder freien Platz
    bool learn_skill(int skill);                // 0x581120: auf Grundstufe 1 in den ersten freien Platz

    HeroInventory& inventory() { return inv_; }
    const HeroInventory& inventory() const { return inv_; }

    // Bogen und Kampfwerte, auf dem Stand der Ausrüstung (refresh).
    const rules::CharacterSheet& sheet() const { return sheet_; }
    const rules::CombatBlock& block() const { return block_; }
    const CreatureRecord& class_record() const { return *class_record_; }
    // Eingabe für rules::check_requirements: Klasse, Stufe, Attribute und Fertigkeiten mit Items.
    rules::RequirementInput requirements() const;

    // Rechnet Bogen und Kampfwerte neu, wenn sich das Inventar geändert hat; true, wenn neu gerechnet wurde.
    bool refresh();
    void set_health(int h);
    // Erfahrung dazu; über eine Stufengrenze: Stufe neu, Leben voll, Punkte (rules::points_for_levels).
    void add_experience(uint32_t xp);
    // GiveStat und GiveSkill (138, 139): freie Punkte dazu.
    void add_points(int attribute, int skill) {
        attribute_points_ += attribute;
        skill_points_ += skill;
    }
    // Spielstand (game/savegame.h): Bogen (Stufe, Erfahrung, verteilte Punkte, Fertigkeiten), Kampfkünste, Punkte,
    // Leben und das ganze Inventar. Abgeleitetes (Kampfwerte, Ausrüstungswerte, Gold im Bogen) rechnet restore neu.
    struct Restore {
        rules::CharacterSheet sheet;
        std::vector<HeroArt> arts;
        int attribute_points = 0, skill_points = 0, health = 0;
        HeroInventory inventory;
        int skills_to_learn = 0;
        HeroCombos combos{};
        ArtBar art_bar;
        LastFoe last_foe{};
        HeroPotions potions{};
        bool hardcore = false;
    };
    void restore(Restore r);

    const LastFoe& last_foe() const { return last_foe_; }
    void set_last_foe(const LastFoe& foe) { last_foe_ = foe; }

    // Bequem für Kisten und Beute (Paket interact): Gegenstand des Typs in den Rucksack, 0 ohne Platz.
    uint32_t give_item(uint32_t type, const ItemValues* values = nullptr);

private:
    void load(const HeroTemplate& t, uint32_t hero_class, bool other_weapon_sets);
    void recompute();
    rules::SetSums count_sets();

    rules::Difficulty difficulty_ = rules::Difficulty::Bronze;
    std::unordered_map<int, int> set_counts_;
    const GameData& gd_;
    std::string name_;
    const CreatureRecord* class_record_ = nullptr;
    rules::CharacterSheet sheet_;
    rules::CombatBlock block_;
    HeroInventory inv_;
    std::vector<HeroArt> arts_;
    HeroCombos combos_{};
    ArtBar art_bar_;
    LastFoe last_foe_;
    HeroPotions potions_;
    HeroBoost boost_;
    rules::RiderBonus rider_;
    int health_ = 0;
    bool hardcore_ = false;
    int attribute_points_ = 0, skill_points_ = 0, skills_to_learn_ = 0;
    uint32_t seen_revision_ = 0xFFFFFFFFu;
};

}  // namespace sacred::game
