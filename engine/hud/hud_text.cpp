#include "hud/hud_text.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "game/arts.h"
#include "game/hero_character.h"
#include "game/shown_damage.h"
#include "game/trade.h"
#include "gamedata/gamedata.h"
#include "gamedata/hero_template.h"
#include "hud/hud_layout.h"
#include "rules/balance.h"
#include "rules/character.h"
#include "rules/combat.h"
#include "rules/item_sets.h"
#include "rules/smith.h"

namespace sacred::hud {
namespace {

constexpr uint32_t kWhite = 0xffffffffu, kRed = 0xffff0000u, kGreen = 0xff30ff30u, kGrey = 0xffafafafu;
// Farben der Schadensarten in den Zeilen (inventory.md §9, Punkt 7): physisch, Feuer, Magie, Gift.
constexpr uint32_t kKindColor[4] = {0xffffffa0u, 0xffffa0a0u, 0xffa0a0ffu, 0xffa0ffa0u};

std::string fmt(const char* f, int a) {
    char b[64];
    std::snprintf(b, sizeof(b), f, a);
    return b;
}

std::string label(const std::string& word, const std::string& value) {
    return word + ": " + value;
}

}  // namespace

std::string res_text(const GameData& gd, uint32_t number) {
    return gd.texts.text_by_number(number);
}

std::string item_name(const GameData& gd, const game::InventoryItem& it) {
    if (it.name_key) {
        const std::string s = gd.texts.text(it.name_key & 0x7fffffffu);
        if (!s.empty()) return s;
    }
    std::string s = gd.texts.text_by_number(it.type);
    if (s.empty() && it.type < gd.items.size()) s = gd.items[it.type].name();
    return s;
}

uint32_t item_name_color(const game::InventoryItem& it, bool set_piece) {
    if (set_piece) return 0xff15ff25u;
    if (it.category == rules::cat::Rune) {
        // Farbe der letzten Klasse (0x43C250).
        static const std::pair<uint32_t, uint32_t> cls[] = {
            {0x800000, 0xffff6c00u}, {0x400000, 0xff00ffffu}, {0x20, 0xffb75555u}, {0x10, 0xff228b22u},
            {0x8, 0xffa020f0u},      {0x4, 0xff6c4ce5u},      {0x2, 0xffe38217u},  {0x1, 0xff87cefau}};
        for (const auto& c : cls)
            if (it.values.flags & c.first) return c.second;
    }
    const uint32_t q = (it.values.flags >> 16) & 0xF;
    if (q >= 15) return 0xffc19a33u;
    if (q >= 12) return 0xfff0e040u;
    if (q >= 5) return 0xffa0a0ffu;
    return 0xffefefefu;
}

uint32_t item_shown_price(const GameData& gd, const game::InventoryItem& it, int charisma, int hero_level,
                          int trading_level) {
    const rules::Balance b(gd.balance);
    const uint32_t base = rules::trade_worth(b, it.values, it.category, it.socketed);
    return rules::sell_price(b, base, trading_level, charisma, hero_level);
}

uint32_t item_full_worth(const GameData& gd, const game::InventoryItem& it) {
    return rules::item_worth(rules::Balance(gd.balance), it.values, it.category);
}

// A hero who can trade also sees what the item is worth (0x5C57D8: "%s: %d (%d)").
static std::string price_line(const GameData& gd, const game::InventoryItem& it, uint32_t price, int trading) {
    std::string line = label(res_text(gd, 1055), std::to_string(price));
    if (trading > 0) line += " (" + std::to_string(item_full_worth(gd, it)) + ")";
    return line;
}

// "Needs <skill>: <level>" for an item with a skill requirement (0x5C66C8), red while it is missing.
static void add_skill_requirement(const GameData& gd, const ItemValues& v, const rules::RequirementInput& who,
                                  std::vector<TipLine>& out) {
    if (v.skill == 0 || v.skill_level == 0) return;
    int have = 0;
    for (const auto& s : who.skills)
        if (s.first == v.skill) have = s.second;
    const std::string needed = res_text(gd, 1108) + " " + res_text(gd, uint32_t(9399 + v.skill));
    out.push_back({label(needed, std::to_string(v.skill_level)), have >= v.skill_level ? kWhite : kRed});
}

// How much the item slows this hero: weapons the attack (1169), armour the walk (1168). 0x5C5E63, 0x5C8B00.
static void add_slowing_line(const GameData& gd, const game::InventoryItem& it, const game::HeroCharacter& hero,
                             std::vector<TipLine>& out) {
    const auto level_of = [&](int skill) {
        for (const rules::SkillSlot& s : hero.block().skills)
            if (skill != 0 && s.id == skill) return s.level;
        return 0;
    };
    const bool weapon = it.category == rules::cat::Weapon;
    double share = 1;
    if (weapon) {
        const int skill = rules::weapon_skill_of(it.weapon_kind, int((it.values.flags >> 8) & 0xFF));
        share = rules::weapon_speed_share(it.values.level, hero.level(), level_of(skill));
    } else if (rules::is_armour(it.category)) {
        share =
            rules::armour_pace_share(rules::armour_piece(gd, it.values), hero.level(), level_of(rules::kSkillArmour));
    }
    if (std::fabs(share) <= 0.01 || std::fabs(share - 1) <= 0.01) return;
    char value[32];
    std::snprintf(value, sizeof(value), "- %5.2f%%", 100 - share * 100);
    out.push_back({label(res_text(gd, weapon ? 1169 : 1168), value), kWhite});
}

std::vector<TipLine> item_tooltip(const GameData& gd, const game::InventoryItem& it, const game::HeroCharacter& hero,
                                  const uint32_t* price) {
    std::vector<TipLine> out;
    const ItemValues& v = it.values;
    const rules::RequirementInput who = hero.requirements();
    const rules::CombatBlock& blk = hero.block();
    const int set = rules::SetIndex(gd.sets).set_of(it.type);
    out.push_back({item_name(gd, it), item_name_color(it, set != 0)});
    if (set) out.push_back({gd.texts.text_by_name("SetName" + std::to_string(set)), 0xffffd070u});
    if (rules::check_requirements(v, who) == rules::RequirementResult::WrongClass ||
        (it.category == rules::cat::Weapon && !rules::class_may_wield(who.hero_class, it.weapon_kind, it.type)))
        out.push_back({gd.texts.text_by_name("UI_ITEM_CANTUSE"), kRed});
    const int trading = game::shop_hero(hero, rules::Difficulty::Bronze).skill(rules::kSkillTrading);
    const uint32_t shown =
        price ? *price : item_shown_price(gd, it, blk.attributes[rules::kCharisma], hero.level(), trading);
    out.push_back({price_line(gd, it, shown, trading), kWhite});
    // Schaden (1176) mit den Faktoren des Helden, Schutz (1177) als Summe der Widerstände.
    int lo = 0, hi = 0, prot = 0;
    for (int k = 0; k < 4; ++k) {
        lo += int(std::floor(float(v.damage_min[k]) * blk.damage_factor[size_t(k)]));
        hi += int(std::floor(float(v.damage_max[k]) * blk.damage_factor[size_t(k)]));
        prot += v.resist[k];
    }
    if (hi > 0) out.push_back({label(res_text(gd, 1176), std::to_string(lo) + "-" + std::to_string(hi)), kGreen});
    if (prot > 0 && it.category != rules::cat::Weapon)
        out.push_back({label(res_text(gd, 1177), std::to_string(prot)), kGreen});
    add_slowing_line(gd, it, hero, out);
    if (v.level) out.push_back({label(res_text(gd, 1070), std::to_string(v.level)), kWhite});
    if (v.attack) out.push_back({label(res_text(gd, 1074), fmt("%+d", v.attack)), kWhite});
    if (v.defense) out.push_back({label(res_text(gd, 1075), fmt("%+d", v.defense)), kWhite});
    for (int k = 0; k < 4; ++k) {
        if (!v.damage_max[k]) continue;
        const std::string val = v.damage_min[k]
                                    ? std::to_string(v.damage_min[k]) + "-" + std::to_string(v.damage_max[k])
                                    : std::to_string(v.damage_max[k]);
        out.push_back({label(res_text(gd, uint32_t(1078 + k)), val), kKindColor[k]});
    }
    // Anforderungen (INVENTAR_MIN_*), rot, wenn der Held sie nicht erfüllt.
    struct Req {
        const char* key;
        int need, have;
    };
    const Req reqs[] = {{"INVENTAR_MIN_LEVEL", v.required_level, who.level},
                        {"INVENTAR_MIN_FORCE", v.required[0], who.attributes[rules::kStrength]},
                        {"INVENTAR_MIN_DEX", v.required[1], who.attributes[rules::kDexterity]},
                        {"INVENTAR_MIN_CHARISMA", v.required[2], who.attributes[rules::kCharisma]},
                        {"INVENTAR_MIN_END", v.required[3], who.attributes[rules::kEndurance]}};
    for (const Req& r : reqs)
        if (r.need > 0)
            out.push_back(
                {label(gd.texts.text_by_name(r.key), std::to_string(r.need)), r.have >= r.need ? kWhite : kRed});
    add_skill_requirement(gd, v, who, out);
    if (prot > 0) {
        std::string s = res_text(gd, 1195) + ":";
        for (int k = 0; k < 4; ++k)
            if (v.resist[k]) s += " " + std::to_string(v.resist[k]);
        out.push_back({s, 0xff007700u});
    }
    add_bonus_lines(gd, v, out);
    if (it.category == rules::cat::Rune) out.push_back({res_text(gd, 1010), kGrey});
    if (set) add_set_lines(gd, it.type, hero, out);
    if (it.category == rules::cat::Potion) {
        const int size = rules::healing_potion_size(it.type);
        if (size >= 0) {
            const rules::Balance b(gd.balance);
            const int pct = rules::healing_percent(b, static_cast<rules::PotionSize>(size), rules::Difficulty::Bronze);
            out.push_back({gd.texts.text_by_name("POTION_GENERIC_RED_USE") + " " + std::to_string(pct) + "%", kGrey});
        }
        out.push_back({res_text(gd, 1012), kGrey});
    }
    return out;
}

// The alpha of the icon of each kind: its share of the greatest.
static std::array<int, 4> shares(const rules::PerKind& damage) {
    const float most = *std::max_element(damage.begin(), damage.end());
    std::array<int, 4> out{};
    for (size_t k = 0; k < out.size(); ++k) out[k] = most > 0 ? int(255.0f * damage[k] / most) : 0;
    return out;
}

StatsView stats_view(const game::HeroCharacter& hero) {
    StatsView s;
    const rules::CombatBlock& b = hero.block();
    s.name = hero.name();
    s.level = hero.level();
    s.experience = hero.experience();
    s.next_level = rules::experience_for_level(s.level);
    s.to_next = s.next_level > s.experience ? s.next_level - s.experience : 0;
    const uint32_t start = s.level > 1 ? rules::experience_for_level(s.level - 1) : 0;
    s.level_share =
        s.next_level > start ? float(s.experience - std::min(s.experience, start)) / float(s.next_level - start) : 0;
    s.health = hero.health();
    s.max_health = b.max_health;
    s.attack = int(b.attack);
    s.defense = int(b.defense);
    if (hero.last_foe().type) s.hit_chance = rules::hit_chance_percent(b.attack, float(hero.last_foe().defense));
    for (int k = 0; k < 4; ++k) {
        s.resist[size_t(k)] = int(std::floor(b.resistance[size_t(k)] + 0.5f));
        s.resist_sum += s.resist[size_t(k)];
    }
    const game::ShownDamage weapon = game::shown_weapon_damage(hero), art = game::shown_art_damage(hero);
    s.damage_min = weapon.total_least;
    s.damage_max = weapon.total_most;
    s.damage_share = shares(weapon.most);
    s.art_min = art.total_least;
    s.art_max = art.total_most;
    s.art_share = shares(art.most);
    s.gold = hero.inventory().gold();
    const rules::CharacterSheet& sh = hero.sheet();
    rules::StatInput bare = sh.stats;
    bare.item_attr = {};
    const std::array<int, rules::kAttributes> without = rules::attributes_of(bare);
    for (int k = 0; k < 6; ++k) {
        s.attributes[size_t(k)] = b.attributes[size_t(k)];
        s.raised[size_t(k)] = b.attributes[size_t(k)] > without[size_t(k)];
    }
    for (size_t i = 0; i < sh.skills.size(); ++i) {
        const int level = i < b.skills.size() ? b.skills[i].level : sh.skills[i].level;
        s.skills.push_back({sh.skills[i].id, level, level > sh.skills[i].level, sh.skills[i].level >= sh.level});
    }
    s.attribute_points = hero.attribute_points();
    s.skill_points = hero.skill_points();
    s.skills_to_learn = hero.skills_to_learn();
    return s;
}

std::vector<StatsText> stats_lower_part(const GameData& gd, const StatsView& v) {
    auto range = [](int least, int most) { return std::to_string(least) + "-" + std::to_string(most); };
    const float label = 8, middle = 143, edge = 248;
    return {{res_text(gd, 1073), label, kStatsRowHealth},
            {std::to_string(v.health) + "/" + std::to_string(v.max_health), edge, kStatsRowHealth, true},
            {res_text(gd, 1119), label, kStatsRowToNext},
            {std::to_string(v.to_next), edge, kStatsRowToNext, true},
            {res_text(gd, 1074), label, kStatsRowA},
            {std::to_string(v.attack), middle, kStatsRowA, true},
            {res_text(gd, 1117), edge, kStatsRowA, true},
            {res_text(gd, 1075), label, kStatsRowD},
            {std::to_string(v.defense), middle, kStatsRowD, true},
            {std::to_string(v.hit_chance) + "%", edge, kStatsRowD, true},
            {res_text(gd, 1087), label, kStatsRowWeapon},
            {range(v.damage_min, v.damage_max), edge, kStatsRowWeapon, true},
            {res_text(gd, 1089), label, kStatsRowArts},
            {range(v.art_min, v.art_max), edge, kStatsRowArts, true},
            {res_text(gd, 1077), label, kStatsRowResist},
            {std::to_string(v.resist_sum), edge, kStatsRowResist, true}};
}

std::vector<TipLine> combo_lines(const GameData& gd, const HeroCombo& c, bool with_time) {
    std::vector<TipLine> out;
    for (size_t i = 0; i < 4; ++i) {
        const int name = c.arts[i] ? game::art_name_text(int(c.arts[i] & 0xffff)) : 0;
        if (name) out.push_back({res_text(gd, uint32_t(name)) + ": " + std::to_string(c.levels[i])});
    }
    if (with_time) {
        char time[32];
        std::snprintf(time, sizeof(time), "%.1f", double(c.speed == 0 ? c.wait : c.wait / c.speed));
        out.push_back({res_text(gd, 1107) + ": " + time + res_text(gd, 1146)});
    }
    return out;
}

}  // namespace sacred::hud
