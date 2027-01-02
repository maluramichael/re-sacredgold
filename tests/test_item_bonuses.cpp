// Item bonuses that count all the time (switch at 0x57A59C of Stats_Recompute): 844, 845, 847 to 851, 860 and 864,
// each on a hero who wears one piece with nothing but that bonus (docs/module-rules.md "Itemboni").
#include <cmath>
#include <stdexcept>
#include <string>

#include "art_fixture.h"
#include "game/clock.h"
#include "game/savegame.h"
#include "hud/hud_text.h"
#include "rules/loot.h"
#include "rules/runes.h"

namespace {

constexpr uint32_t kPiece = 4088;  // a piece of armour of the Seraphim
constexpr int32_t kSheep = 530, kPig = 520;

// The piece with the one bonus and nothing else.
game::InventoryItem bonus_piece(const GameData& g, int effect, int value) {
    game::InventoryItem it = game::make_inventory_item(g, kPiece);
    ItemValues v;
    v.type = it.values.type;
    v.bonus_effect[0] = uint32_t(effect);
    v.bonus_value[0] = int16_t(value);
    it.values = v;
    return it;
}

uint32_t wear(game::HeroCharacter& hero, const GameData& g, int effect, int value) {
    const game::InventoryItem it = bonus_piece(g, effect, value);
    const int slot =
        rules::first_free_slot(hero.hero_class(), hero.inventory().worn(), it.category, it.type, it.weapon_kind);
    const uint32_t id = slot >= 0 ? hero.inventory().add_equipped(it, slot) : 0;
    check(id != 0, "the piece with effect " + std::to_string(effect) + " is worn");
    hero.refresh();
    return id;
}

GameData load_data(const std::string& dir) {
    const Vfs vfs(dir, "");
    return GameData::load(vfs);
}

const HeroArt& art(const game::HeroCharacter& hero, int id) {
    for (const HeroArt& a : hero.arts())
        if (a.id == id) return a;
    throw std::runtime_error("the hero has no art " + std::to_string(id));
}

bool close_to(float a, float b) {
    return std::fabs(a - b) < 0.001f;
}

// Minutes the clock of the session runs in so many seconds from that time of day on.
int minutes_passed(ArtFixture& f, int from, double seconds) {
    const int now = f.s->day_minute();
    f.s->restore_time(f.s->time() + ((from - now + game::kMinutesPerDay) % game::kMinutesPerDay) * 60.0 /
                                        game::kGameSecondsPerSecond);
    const int start = f.s->day_minute();
    f.run(seconds);
    return f.s->day_minute() - start;
}

int32_t first_horse(const GameData& g) {
    for (int32_t t = 1; t < int32_t(g.items.size()); ++t)
        if (const CreatureRecord* r = g.creatures.find(uint32_t(t)))
            if (r->creature_class == 4) return t;
    throw std::runtime_error("Creature.pak has no horse");
}

uint32_t put_animal(ArtFixture& f, int32_t type, int cells, uint32_t flags) {
    game::Creature c;
    c.type = type;
    c.origin = game::Origin::Fill;
    c.flags = flags;
    c.flags_set = flags != 0;
    c.x = c.home_x = f.hero().x + cells * 32.0;
    c.y = c.home_y = f.hero().y;
    return f.s->population().add_creature(c).id;
}

}  // namespace

SACRED_TEST_DATA(rules_item_bonus_percent) {
    const GameData g = load_data(game_dir);
    for (const int effect : {847, 848, 860}) {
        game::HeroCharacter hero(g, rules::kSeraphim);
        const uint32_t plain = wear(hero, g, 0, 0);
        const rules::CombatBlock before = hero.block();
        const hud::StatsView plain_sheet = hud::stats_view(hero);
        hero.inventory().remove(plain);
        wear(hero, g, effect, 20);
        const rules::CombatBlock& after = hero.block();
        const std::string name = std::to_string(effect) + ": ";
        for (int k = 0; k < rules::kDamageKinds; ++k) {
            check(effect == 847 ? after.resistance[k] > before.resistance[k]
                                : close_to(after.resistance[k], before.resistance[k]),
                  name + "resistance " + std::to_string(k));
            const float more = effect == 860 ? 0.2f : 0.0f;
            check(close_to(after.damage_factor[k], before.damage_factor[k] + more) &&
                      close_to(after.spell_factor[k], before.spell_factor[k] + more),
                  name + "factors of damage and spells " + std::to_string(k));
        }
        const float more = effect == 848 ? 0.2f : 0.0f;
        check(close_to(after.attack_factor, before.attack_factor + more) &&
                  close_to(after.defense_factor, before.defense_factor + more),
              name + "factors of attack and defence");
        check((effect == 848) == (after.attack > before.attack && after.defense > before.defense),
              name + "attack " + num(before.attack) + " to " + num(after.attack));
        const hud::StatsView sheet = hud::stats_view(hero);
        check((effect == 848) == (sheet.attack > plain_sheet.attack && sheet.defense > plain_sheet.defense) &&
                  (effect == 847) == (sheet.resist_sum > plain_sheet.resist_sum) &&
                  (effect == 860) == (sheet.damage_max > plain_sheet.damage_max),
              name + "the character sheet shows it");
    }
}

SACRED_TEST_DATA(rules_item_bonus_all_skills) {
    const GameData g = load_data(game_dir);
    game::HeroCharacter hero(g, rules::kSeraphim);
    const std::vector<rules::SkillSlot> before = hero.block().skills;
    wear(hero, g, 849, 3);
    const std::vector<rules::SkillSlot>& after = hero.block().skills;
    check(!before.empty() && after.size() == before.size(), "the hero holds skills");
    for (size_t i = 0; i < before.size() && i < after.size(); ++i)
        check(after[i].level == before[i].level + 3, "849 raises skill " + std::to_string(before[i].id));
    const hud::StatsView sheet = hud::stats_view(hero);
    for (size_t i = 0; i < before.size() && i < sheet.skills.size(); ++i)
        check(sheet.skills[i].level == before[i].level + 3 && sheet.skills[i].raised,
              "849: the sheet shows it in blue");
}

SACRED_TEST_DATA(rules_item_bonus_all_arts) {
    const GameData g = load_data(game_dir);
    constexpr int kSpell = 18, kBolts = 1019, kBlow = 1071;
    for (const int effect : {844, 845}) {
        game::HeroCharacter hero(g, rules::kSeraphim);
        for (const int id : {kSpell, kBolts, kBlow})
            check(rules::read_rune(hero.mutable_arts(), id, rules::kSeraphim), "rune " + std::to_string(id));
        wear(hero, g, effect, 2);
        const int spells = effect == 844 ? 2 : 0;
        const std::string name = std::to_string(effect) + ": ";
        check(art(hero, kSpell).temp_level == spells, name + "the spell");
        check(art(hero, kBolts).temp_level == spells, name + "1019 counts as a spell (0x57AA18, 0x57AAAA)");
        check(art(hero, kBlow).temp_level == 2 - spells, name + "the combat art");
    }
    // The Dwarf gets nothing from 844 (0x57AA66).
    game::HeroCharacter dwarf(g, rules::kDwarf);
    HeroArt spell;
    spell.kind = 1;
    spell.id = kSpell;
    dwarf.mutable_arts().push_back(spell);
    wear(dwarf, g, 844, 2);
    check(art(dwarf, kSpell).temp_level == 0, "844 does nothing for the Dwarf");
}

SACRED_TEST_DATA(combat_item_bonus_clock) {
    // 24 game seconds a second: 25 s are 10 minutes. Value 5 halves the speed of its part of the day, 10 would stop
    // the clock, and the original then takes the normal speed (0x417640, 0x417680).
    constexpr int kNoon = 12 * 60, kMidnight = 24 * 60 - 60;
    struct Case {
        int effect, value, by_day, by_night;
    };
    for (const Case& c : {Case{0, 0, 10, 10}, Case{850, 5, 10, 5}, Case{851, 5, 5, 10}, Case{850, 10, 10, 10}}) {
        ArtFixture f(game_dir, rules::kSeraphim);
        wear(f.ch(), f.s->data(), c.effect, c.value);
        const int day = minutes_passed(f, kNoon, 25), night = minutes_passed(f, kMidnight, 25);
        check(std::abs(day - c.by_day) <= 1 && std::abs(night - c.by_night) <= 1,
              std::to_string(c.effect) + " with " + std::to_string(c.value) + ": " + std::to_string(day) +
                  " minutes by day, " + std::to_string(night) + " by night");
        if (c.effect != 851) continue;
        const int clock = f.s->day_minute();
        const std::vector<uint8_t> save = game::save_session(*f.s);
        const ArtFixture other(game_dir, rules::kSeraphim);
        check(game::load_session_state(*other.s, ByteView(save.data(), save.size()), nullptr), "the save loads");
        check(other.s->day_minute() == clock, "the save keeps the time of day");
    }
}

SACRED_TEST_DATA(combat_item_bonus_animals) {
    ArtFixture f(game_dir, rules::kSeraphim);
    const uint32_t sheep = put_animal(f, kSheep, 8, 0x40), pig = put_animal(f, kPig, 9, 0);
    const uint32_t pet = put_animal(f, kSheep, 10, 0x104), horse = put_animal(f, first_horse(f.s->data()), 11, 8);
    f.run(0.5);
    check(!f.combat().attackable(sheep) && !f.combat().attackable(pig), "animals are friends of the hero");
    const uint32_t ring = wear(f.ch(), f.s->data(), 864, 2);
    const uint32_t late = put_animal(f, kPig, 12, 0);
    f.run(0.5);
    check(f.combat().attackable(sheep) && f.combat().attackable(pig), "864: the hero can strike animals");
    check(!f.combat().attackable(pet) && !f.combat().attackable(horse), "864: no follower and no horse");
    check(f.creature(sheep)->flags == 0x40 && f.creature(late)->flags == 1,
          "864: a grazing animal stays one, a new one without a word of its own wakes as a foe (0x542B20)");
    const std::vector<uint8_t> save = game::save_session(*f.s);
    f.ch().inventory().remove(ring);
    f.ch().refresh();
    f.run(0.5);
    check(!f.combat().attackable(sheep) && !f.combat().attackable(pig) && !f.combat().attackable(late),
          "without the piece they are friends again");
    ArtFixture other(game_dir, rules::kSeraphim);
    check(game::load_session_state(*other.s, ByteView(save.data(), save.size()), nullptr), "the save loads");
    check(other.creature(sheep) && !other.creature(sheep)->hostile, "the save holds the animal's own side");
    other.run(0.5);
    check(other.combat().attackable(sheep), "loaded with the piece worn: a foe again");
}
