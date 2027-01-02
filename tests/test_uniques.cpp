// Einzigartige, Sets und Runen (Karte 3709): Setboni am Helden, Beute der Schlüssel 0 und 1, Runen lesen und die
// Tooltips. Herkunft der Zahlen: OpenSacred docs/re/sets.md, items.md, arts.md (Adressen der GOG-Exe 2.28).
#include <algorithm>
#include <memory>
#include <string>

#include "assets/vfs.h"
#include "check.h"
#include "game/hero_character.h"
#include "gamedata/gamedata.h"
#include "hud/hud_text.h"
#include "rules/loot.h"
#include "rules/runes.h"

using namespace sacred;
using namespace sacred::rules;
using sacred::test::check;

namespace {

const GameData& data(const std::string& game_dir) {
    static std::unique_ptr<GameData> g;
    if (!g) {
        Vfs vfs(game_dir, "");
        g = std::make_unique<GameData>(GameData::load(vfs));
    }
    return *g;
}

uint32_t wear(game::HeroCharacter& hero, const GameData& g, uint32_t type) {
    game::HeroInventory& inv = hero.inventory();
    const game::InventoryItem it = game::make_inventory_item(g, type);
    const int slot = first_free_slot(hero.hero_class(), inv.worn(), it.category, type, it.weapon_kind);
    const uint32_t id = slot >= 0 ? inv.add_equipped(it, slot) : 0;
    hero.refresh();
    return id;
}

uint32_t carry(game::HeroCharacter& hero, const GameData& g, uint32_t type) {
    return hero.inventory().add_item(game::make_inventory_item(g, type));
}

const HeroArt* art(const game::HeroCharacter& hero, int id) {
    for (const HeroArt& a : hero.arts())
        if (a.id == id) return &a;
    return nullptr;
}

}  // namespace

SACRED_TEST_DATA(rules_set_bonuses) {
    const GameData& g = data(game_dir);
    // Set 7 (Seraphim): ab 3 Teilen Angriffstempo + floor(20 D).
    game::HeroCharacter hero(g, kSeraphim);
    const SetIndex sets(g.sets);
    for (uint32_t t : {4088u, 4077u}) wear(hero, g, t);
    const int two = hero.block().attack_speed;
    check(wear(hero, g, 4090) != 0, "drittes Teil angelegt");
    check(hero.set_counts().count(7) && hero.set_counts().at(7) == 3, "drei Teile von Set 7 gezählt");
    HeroInput in = game::hero_input_with_hands(hero.sheet(), hero.inventory());
    const Balance b(g.balance);
    const CombatBlock without = compute_hero_block(b, hero.class_record(), in);
    check(hero.block().attack_speed == std::min(220, without.attack_speed + 20),
          "Set 7: Angriffstempo +20 auf Bronze: " + std::to_string(without.attack_speed) + " -> " +
              std::to_string(hero.block().attack_speed) + " (mit zwei Teilen " + std::to_string(two) + ")");
    hero.set_difficulty(Difficulty::Niobium);
    check(hero.block().attack_speed == std::min(220, without.attack_speed + 46), "auf Niob +floor(20 * 2,34)");
    // Set 2: Attribute a1 und a3; Set 22: Widerstand; Zeilen je Teilezahl.
    const SetSums s2 = set_sums({{2, 5}}, Difficulty::Bronze);
    check(s2.attributes[kEndurance] == 10 && s2.attributes[kPhysRegen] == 10 && s2.skills.size() == 3,
          "Set 2 mit 5 Teilen: a1 und a3 +10, drei Fertigkeiten");
    check(active_set_bonuses(2, 2).empty() && set_sums({{19, 5}}, Difficulty::Bronze).all_arts == 2 &&
              set_sums({{63, 4}}, Difficulty::Bronze).attack_speed == 0 &&
              set_sums({{63, 4}}, Difficulty::Bronze, {63}).attack_speed == 10,
          "Schwellen, Set 19 alle Künste, Set 63 nur mit vollen Sockeln");
    for (int s : sets.sets())
        for (const SetBonus& row : set_bonus_rows(s))
            check(row.pieces <= std::max(sets.piece_count(s), 1),
                  "Set " + std::to_string(s) + ": Schwelle " + std::to_string(row.pieces) + " erreichbar");
}

SACRED_TEST_DATA(rules_unique_drops) {
    const GameData& g = data(game_dir);
    const LootTables t(g);
    const SetIndex sets(g.sets);
    check(t.uniques().size() > 300, "Liste der Einzigartigen: " + std::to_string(t.uniques().size()));
    Random r(7);
    int found = 0, set_found = 0, wrong = 0;
    for (int i = 0; i < 400; ++i) {
        if (const uint32_t u = roll_unique(t, r, 1712, 60)) {
            ++found;
            const ItemValues v = record_values(g, u);
            if ((v.flags & 0xF0000u) != 0xF0000u || sets.set_of(u) || v.required_level > 60) ++wrong;
        }
        if (const uint32_t p = roll_set_piece(t, r, kSeraphim, 60, {})) {
            ++set_found;
            if (!sets.set_of(p)) ++wrong;
        }
    }
    check(found > 60 && found < 180 && set_found > 200 && wrong == 0,
          "Schlüssel 0 in etwa 30 %, Setteile für Stufe 60: " + std::to_string(found) + ", " +
              std::to_string(set_found) + ", falsch " + std::to_string(wrong));
    // Angehoben: unter der eigenen Stufe der Satz, weit darüber wachsen Stufe und Schaden.
    const uint32_t sword = 7525;  // Setteil (Waffe)
    const ItemValues base = record_values(g, sword);
    const ItemValues low = raised_item(t, sword, 1, Difficulty::Bronze);
    const ItemValues high = raised_item(t, sword, base.level + 60, Difficulty::Bronze);
    check(high.level > base.level + 20 && high.damage_max[0] > low.damage_max[0] &&
              high.required_level > low.required_level,
          "Anheben: Stufe " + std::to_string(base.level) + " -> " + std::to_string(high.level) + ", Schaden " +
              std::to_string(low.damage_max[0]) + " -> " + std::to_string(high.damage_max[0]));
    // In der Beute kommen beide vor.
    DropContext c;
    c.creature_type = 200;
    c.creature_level = c.hero_level = 60;
    c.boss = true;
    int uniques = 0, pieces = 0;
    for (int i = 0; i < 1500; ++i)
        for (const DropItem& d : roll_drops(t, r, c)) {
            if (d.kind != DropItem::Item) continue;
            if (d.quality_key == 1 && sets.set_of(d.type)) ++pieces;
            if (d.quality_key == 0 && (d.values.flags & 0xF0000u) == 0xF0000u) ++uniques;
        }
    check(uniques > 0 && pieces > 0,
          "Bossbeute: " + std::to_string(uniques) + " Einzigartige, " + std::to_string(pieces) + " Setteile");
}

SACRED_TEST_DATA(rules_rune_reading) {
    const GameData& g = data(game_dir);
    // Im Original gesehen (OpenSacred inventory.md, 3525): 5570 lehrt die Seraphim 1070, 5569 hebt 1071 auf 2,
    // die Rune 5553 des Gladiators bleibt.
    game::HeroCharacter hero(g, kSeraphim);
    const int before = art(hero, 1071) ? art(hero, 1071)->level : 0;
    const uint32_t a = carry(hero, g, 5570), b = carry(hero, g, 5569), c = carry(hero, g, 5553);
    check(a && b && c, "drei Runen im Rucksack");
    check(!art(hero, 1070) && hero.read_rune(a) && art(hero, 1070) && art(hero, 1070)->level == 1 &&
              !hero.inventory().item(a),
          "5570 lehrt 1070 und ist verbraucht");
    check(hero.read_rune(b) && art(hero, 1071) && art(hero, 1071)->level == before + 1 && before == 1,
          "5569 hebt 1071 von 1 auf 2");
    check(!hero.read_rune(c) && hero.inventory().item(c), "die Rune des Gladiators bleibt");
    // Bonus eines Items auf die Kunst: Klassenvarianten zählen füreinander, Vampirin lernt ihr Paar.
    std::vector<HeroArt> arts;
    check(read_rune(arts, 1073, kVampiressDay) && arts.size() == 2 && arts[1].id == 1038 && arts[1].level == 1,
          "Vampirin: 1073 mit der Nachtkunst 1038");
    apply_art_bonuses(arts, kVampiressDay, {{1057, 2}}, {}, {1, 0, 0});
    check(arts[0].temp_level == 3 && arts[1].temp_level == 3 && arts[0].level == 1,
          "Rundum eines Items zählt für die eigene Variante, Set für jede Kunst");
}

SACRED_TEST_DATA(hud_item_tooltip_sets) {
    const GameData& g = data(game_dir);
    game::HeroCharacter hero(g, kSeraphim);
    for (uint32_t t : {4088u, 4077u, 4090u}) wear(hero, g, t);
    const game::InventoryItem it = game::make_inventory_item(g, 4088);
    const std::vector<hud::TipLine> lines = hud::item_tooltip(g, it, hero);
    const std::string name = g.texts.text_by_name("SetName7");
    int green = 0, red = 0, active = 0;
    bool titled = false;
    for (const hud::TipLine& l : lines) {
        titled = titled || (l.text == name && l.color == 0xffffd070u);
        if (l.color == 0xff15ff25u) ++green;
        if (l.color == 0xffff0000u && l.text != g.texts.text_by_name("UI_ITEM_CANTUSE")) ++red;
        if (l.color == 0xffffd070u && l.text != name) ++active;
    }
    check(!lines.empty() && lines[0].color == 0xff15ff25u && titled, "Name grün, Setname");
    check(green == 4 && red >= 5 && active == 1,
          "drei Teile grün (plus Name), fünf fehlen, eine wirkende Zeile: " + std::to_string(green) + ", " +
              std::to_string(red) + ", " + std::to_string(active));
    // Bonusplätze: das Starterschwert 7901 zeigt seine Boni.
    std::vector<hud::TipLine> bonus;
    hud::add_bonus_lines(g, game::make_inventory_item(g, 7901).values, bonus);
    check(bonus.size() == 2 && bonus[0].text.find('+') != std::string::npos, "7901 zeigt zwei Boni");
}
