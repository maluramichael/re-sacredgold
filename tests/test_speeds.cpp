// Attack speed, cast speed and pace: start values per class, limits, and what gear above the level costs
// (engine/rules/gear_burden.h, docs/module-rules.md "Speeds").
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "game/hero_character.h"
#include "gamedata/gamedata.h"
#include "hud/hud_text.h"
#include "rules/balance.h"
#include "rules/character.h"
#include "rules/gear_burden.h"
#include "rules/item_rules.h"

using namespace sacred;
using namespace sacred::rules;
using sacred::test::check;

namespace {

constexpr uint32_t kSlowsWalk = 1168, kSlowsAttack = 1169;

const GameData& data(const std::string& game_dir) {
    static std::unique_ptr<GameData> g;
    if (!g) {
        const Vfs vfs(game_dir, "");
        g = std::make_unique<GameData>(GameData::load(vfs));
    }
    return *g;
}

std::string shown(const CombatBlock& k) {
    return std::to_string(k.attack_speed) + "/" + std::to_string(k.cast_speed) + "/" + std::to_string(k.pace);
}

CombatBlock bare_hero(const GameData& g, HeroInput in) {
    in.stats.level = std::max(1, in.stats.level);
    return compute_hero_block(Balance(g.balance), *g.creatures.find(uint32_t(in.hero_class)), in);
}

// The line of the tooltip with this text, empty without one.
std::string line_of(const GameData& g, const std::vector<hud::TipLine>& tip, uint32_t text) {
    const std::string word = hud::res_text(g, text);
    for (const hud::TipLine& l : tip)
        if (!word.empty() && l.text.rfind(word + ":", 0) == 0) return l.text;
    return {};
}

}  // namespace

SACRED_TEST_DATA(speeds_start_of_each_class) {
    const GameData& g = data(game_dir);
    for (const int cls : {1, 2, 3, 4, 5, 6, 8, 9}) {
        HeroInput in;
        in.hero_class = cls;
        const CombatBlock k = bare_hero(g, in);
        const std::string want = cls == kWoodElf ? "100/100/120" : "140/120/130";
        check(shown(k) == want, "class " + std::to_string(cls) + " starts with " + want + ": " + shown(k));
    }
}

SACRED_TEST_DATA(speeds_gear_above_the_level) {
    const GameData& g = data(game_dir);
    HeroInput in;
    in.weapon_skill = 4;
    in.stats.level = 10;
    in.burden.weapon_level = 12;  // (19 / 21)^2 = 0.8186
    in.hero_class = kSeraphim;
    check(bare_hero(g, in).attack_speed == 114, "weapon 2 above: 140 to 114, " + shown(bare_hero(g, in)));
    in.hero_class = kWoodElf;
    check(bare_hero(g, in).attack_speed == 81, "Wood Elf: 100 to 81, " + shown(bare_hero(g, in)));
    in.skills = {{5, 2}};
    check(bare_hero(g, in).attack_speed == 81, "the skill of another weapon does not help");
    in.skills = {{4, 2}};
    check(bare_hero(g, in).attack_speed >= 100, "two levels of the right skill make up for it");
    in.skills.clear();
    in.burden.weapon_level = 60;
    check(bare_hero(g, in).attack_speed == 80, "the Wood Elf stops at 80");
    in.hero_class = kSeraphim;
    check(bare_hero(g, in).attack_speed == 100, "the others at 100");

    in.burden = {};
    in.burden.armour = {{12, 50}, {12, 100}, {10, 100}};  // only the worst counts
    check(bare_hero(g, in).pace == 106, "armour 2 above, whole weight: 130 to 106, " + shown(bare_hero(g, in)));
    in.burden.armour = {{12, 50}};
    check(bare_hero(g, in).pace == 118, "half the weight: 130 to 118, " + shown(bare_hero(g, in)));
    in.skills = {{kSkillArmour, 2}};
    const int trained = bare_hero(g, in).pace;
    in.burden.armour.clear();
    check(trained == bare_hero(g, in).pace, "the armour skill cancels the weight penalty");
    check(trained == 131, "Armour 2 also adds 1.35 to pace before truncation (0x5681E1)");
}

SACRED_TEST_DATA(speeds_burden_reads_the_own_level) {
    const GameData& g = data(game_dir);
    ItemValues blade = g.weapons.find(7901)->values;
    blade.level = 20;
    blade.required_level = 1;
    const GearBurden b = gear_burden(g, {&blade, nullptr});
    check(b.weapon_level == 20 && b.armour.empty(), "a blade counts with its own level, not the required one");
    int pieces = 0;
    for (const WeaponRecord& w : g.weapons.records()) {
        if (w.id() >= g.items.size() || !is_armour(g.items[w.id()].category())) continue;
        const GearBurden one = gear_burden(g, {&w.values});
        if (one.armour.size() == 1 && one.armour[0].weight > 0 && one.armour[0].level == w.values.level) ++pieces;
    }
    check(pieces > 500, std::to_string(pieces) + " pieces of armour have a weight in wpmod.bin");
}

SACRED_TEST_DATA(speeds_hero_and_tooltip) {
    const GameData& g = data(game_dir);
    game::HeroCharacter hero(g, kSeraphim);
    const game::HeroInventory& inv = hero.inventory();
    game::InventoryItem blade = *inv.item(inv.equipped(kRightHand));
    check(line_of(g, hud::item_tooltip(g, blade, hero), kSlowsAttack).empty(), "her own blade does not slow her");
    const int before = hero.block().attack_speed;
    blade.values.level = 4;
    blade.id = 0;
    const double share = weapon_speed_share(4, 1, 0);
    char value[32];
    std::snprintf(value, sizeof(value), ": - %5.2f%%", 100 - share * 100);
    const std::string line = line_of(g, hud::item_tooltip(g, blade, hero), kSlowsAttack);
    check(line == hud::res_text(g, kSlowsAttack) + value, "a blade of level 4 says so: " + line);
    game::HeroInventory& bag = hero.inventory();
    bag.unequip_to_backpack(kRightHand);
    const uint32_t id = bag.add_item(blade);
    check(id && bag.equip_from_backpack(id, hero.requirements()) == game::InventoryResult::Ok && hero.refresh(),
          "she takes it");
    check(hero.block().attack_speed == std::max(100, int(before * share)),
          "and strikes slower: " + std::to_string(before) + " to " + std::to_string(hero.block().attack_speed));

    for (const WeaponRecord& w : g.weapons.records()) {
        if (w.id() >= g.items.size() || g.items[w.id()].category() != cat::Armour) continue;
        game::InventoryItem mail;
        mail.type = w.id();
        mail.category = cat::Armour;
        mail.values = w.values;
        mail.values.level = 40;
        if (armour_piece(g, mail.values).weight <= 0) continue;
        const std::vector<hud::TipLine> tip = hud::item_tooltip(g, mail, hero);
        check(!line_of(g, tip, kSlowsWalk).empty() && line_of(g, tip, kSlowsAttack).empty(),
              "armour of level 40 slows the walk: " + line_of(g, tip, kSlowsWalk));
        mail.values.level = 1;
        check(line_of(g, hud::item_tooltip(g, mail, hero), kSlowsWalk).empty(), "at her level it does not");
        return;
    }
    check(false, "no armour found");
}
