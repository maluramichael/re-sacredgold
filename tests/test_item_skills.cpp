// Skill levels from worn items count like learned ones (0x582450: learned plus bonus, at most 255): the requirement
// check (0x54ACA8), the prices (0x5DEEF5) and the item tooltip (0x5C57D8, 0x5C66C8).
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "game/hero_character.h"
#include "game/trade.h"
#include "gamedata/gamedata.h"
#include "hud/hud_text.h"
#include "rules/item_rules.h"

using namespace sacred;
using sacred::test::check;

namespace {

constexpr uint32_t kBlade = 7901;

// The Seraphim with trading learned to a level.
game::HeroCharacter trader(const GameData& gd, int level) {
    game::HeroCharacter h(gd, 1);
    game::HeroCharacter::Restore r{h.sheet(),           h.arts(),   h.attribute_points(),
                                   h.skill_points(),    h.health(), h.inventory(),
                                   h.skills_to_learn(), h.combos(), h.art_bar()};
    r.sheet.skills.push_back({rules::kSkillTrading, level});
    h.restore(std::move(r));
    return h;
}

void wear_trading_ring(game::HeroCharacter& h, int levels) {
    game::InventoryItem ring;
    ring.category = rules::cat::Ring;
    // Effects 600 + skill - 1 raise one skill (engine/rules/item_sums.cpp).
    ring.values.bonus_effect[0] = uint32_t(599 + rules::kSkillTrading);
    ring.values.bonus_value[0] = int16_t(levels);
    h.inventory().add_equipped(ring, rules::kRing1);
    h.refresh();
}

std::vector<hud::TipLine> lines_with(const std::vector<hud::TipLine>& tip, const std::string& text) {
    std::vector<hud::TipLine> out;
    for (const hud::TipLine& l : tip)
        if (l.text.find(text) != std::string::npos) out.push_back(l);
    return out;
}

}  // namespace

SACRED_TEST_DATA(report_item_skill_levels) {
    const Vfs vfs(game_dir, "");
    const GameData gd = GameData::load(vfs);
    game::HeroCharacter worn = trader(gd, 5);
    wear_trading_ring(worn, 5);
    const game::HeroCharacter learned = trader(gd, 10);
    const game::HeroCharacter bare = trader(gd, 5);

    game::InventoryItem blade = game::make_inventory_item(gd, kBlade);
    blade.values.skill = rules::kSkillTrading;
    blade.values.skill_level = 10;
    const auto met = [&](const game::HeroCharacter& h) {
        return rules::check_requirements(blade.values, h.requirements()) == rules::RequirementResult::Ok;
    };
    check(!met(bare) && met(worn), "trading 5 and a ring with +5 meet a requirement of 10");
    check(game::trade_buy_price(worn, blade) == game::trade_buy_price(learned, blade) &&
              game::trade_buy_price(worn, blade) < game::trade_buy_price(bare, blade),
          "buying as with trading 10");
    check(game::trade_sell_price(worn, blade) == game::trade_sell_price(learned, blade) &&
              game::trade_sell_price(worn, blade) > game::trade_sell_price(bare, blade),
          "selling as with trading 10");
    check(game::shop_hero(worn, rules::Difficulty::Bronze).skill(rules::kSkillTrading) == 10,
          "the goods of a merchant follow trading 10");

    // Text 1108 and the name of the skill.
    const std::string needed = hud::res_text(gd, 1108) + " " + hud::res_text(gd, 9399 + rules::kSkillTrading) + ": 10";
    const auto missing = lines_with(hud::item_tooltip(gd, blade, bare), needed);
    const auto there = lines_with(hud::item_tooltip(gd, blade, worn), needed);
    check(missing.size() == 1 && there.size() == 1 && missing[0].color != there[0].color,
          "the tooltip names the skill and its level, in another colour while it is missing");

    const std::string price = hud::res_text(gd, 1055);
    const auto traded = lines_with(hud::item_tooltip(gd, blade, worn), price);
    const std::string worth = " (" + std::to_string(hud::item_full_worth(gd, blade)) + ")";
    check(traded.size() == 1 && traded[0].text.find(worth) != std::string::npos,
          "a trader sees the worth behind the price");
    const auto plain = lines_with(hud::item_tooltip(gd, blade, game::HeroCharacter(gd, 1)), price);
    check(plain.size() == 1 && plain[0].text.find('(') == std::string::npos, "without trading there is one price");
}
