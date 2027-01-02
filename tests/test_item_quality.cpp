// The quality pass (0x42BF40, 0x5D2E40), the name (0x5C3130) and the keys of the callers.
#include <array>
#include <cstdio>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "game/save_io.h"
#include "game/shared_chest.h"
#include "gamedata/gamedata.h"
#include "hud/hud_text.h"
#include "interact/chest_fill.h"
#include "rules/item_quality.h"
#include "rules/item_rules.h"
#include "rules/loot.h"
#include "rules/shop.h"

using namespace sacred;
using namespace sacred::rules;
using sacred::test::check;

namespace {

const GameData& data(const std::string& game_dir) {
    static std::unique_ptr<GameData> g;
    if (!g) {
        const Vfs vfs(game_dir, "");
        g = std::make_unique<GameData>(GameData::load(vfs));
    }
    return *g;
}

int quality_of(const ItemValues& v) {
    return int((v.flags >> 16) & 0xF);
}

int bonuses_of(const ItemValues& v) {
    int n = 0;
    for (const uint32_t e : v.bonus_effect) n += e != 0 ? 1 : 0;
    return n;
}

bool empty_bonus(const ItemValues& v) {
    for (int s = 0; s < 8; ++s)
        if (v.bonus_effect[s] == 0 && (v.bonus_value[s] != 0 || v.bonus_condition[s] != 0)) return true;
    return false;
}

// A type with a template for each of the big families: sword, armour, helmet, shield, ring, amulet.
constexpr std::array<int, 6> kCategories = {cat::Weapon, cat::Armour, cat::Helmet, cat::Shield, cat::Ring, cat::Amulet};

uint32_t any_type(const LootTables& lt, Random& r, int category) {
    const auto& c = lt.candidates(category);
    return c[size_t(r.below(int(c.size())))].type;
}

game::InventoryItem carried(const MadeItem& m, int category) {
    game::InventoryItem it;
    it.type = m.values.type;
    it.category = category;
    it.values = m.values;
    it.name_key = m.name_key;
    it.size = item_footprint(it.type, category, nullptr);
    return it;
}

}  // namespace

SACRED_TEST_DATA(loot_quality_follows_the_key) {
    const GameData& g = data(game_dir);
    const LootTables lt(g);
    Random r(5240);
    double quality[16] = {}, bonuses[16] = {};
    int made = 0, empty = 0, plain_with_bonus = 0, plain_with_quality = 0;
    for (int key = 0; key < 16; ++key) {
        int n = 0;
        for (int i = 0; i < 1500; ++i) {
            const int category = kCategories[size_t(i) % kCategories.size()];
            const MadeItem m = make_item(lt, r, any_type(lt, r, category), 30, Difficulty::Bronze, key);
            if (!m.made) continue;
            ++n;
            empty += empty_bonus(m.values) ? 1 : 0;
            quality[key] += quality_of(m.values);
            bonuses[key] += bonuses_of(m.values);
            // A ring or an amulet loses its bonus but keeps the quality that it gave (an oddity of the original).
            const bool jewel = category == cat::Ring || category == cat::Amulet;
            if (key == 0 && bonuses_of(m.values) > (jewel ? 0 : 1)) ++plain_with_bonus;
            if (key == 0 && !jewel && quality_of(m.values) > 0) ++plain_with_quality;
        }
        quality[key] /= n, bonuses[key] /= n, made += n;
        std::printf("     key %2d: quality %.2f, bonuses %.2f\n", key, quality[key], bonuses[key]);
    }
    check(made > 20000 && empty == 0, "no bonus without an effect at any key");
    check(plain_with_bonus == 0, "key 0 leaves the magic bonus alone, a ring none");
    check(plain_with_quality < 50 && quality[0] < 3 && quality[7] > 5 && quality[14] > 12,
          "the quality follows the key");
    check(bonuses[7] > bonuses[0] + 0.5 && bonuses[14] > bonuses[7], "a better key gives more bonuses");
}

SACRED_TEST_DATA(loot_drops_have_no_empty_bonus) {
    const GameData& g = data(game_dir);
    const LootTables lt(g);
    DropContext c;
    c.creature_type = 76;
    c.creature_class = 2;
    c.creature_level = 40;
    c.hero_level = 40;
    c.art_levels = 100000;
    Random r(9340);
    int drops = 0, empty = 0, good = 0, named = 0, made = 0;
    while (drops < 10000)
        for (const DropItem& d : roll_drops(lt, r, c)) {
            if (d.kind != DropItem::Item) continue;
            ++drops;
            empty += empty_bonus(d.values) ? 1 : 0;
            if (d.quality_key < 2) continue;
            ++made;
            good += quality_of(d.values) >= 5 ? 1 : 0;
            named += d.name_key != 0 ? 1 : 0;
        }
    std::printf("     %d drops, %d empty bonuses, %d made, %d of quality 5 and more, %d with a name\n", drops, empty,
                made, good, named);
    check(empty == 0, "10,000 drops without an empty bonus");
    check(good > 100 && good < made && named > made / 2, "good and plain drops, most with a name of their own");
}

// Is it the name of a dagger of this band, whatever its element and its digit?
static bool dagger_name(const GameData& g, const std::string& name, int band) {
    static const char* const bands[4] = {"st_", "kl_", "mi_", "gr_"};
    if (name == g.texts.text_by_name("EWT_Dolch")) return true;
    for (const char* element : {"ph_", "fe_", "ma_", "gi_"})
        for (const char* digit : {"", "1", "2", "3", "4", "5"})
            if (name == g.texts.text_by_name(std::string("Gen_") + bands[band] + element + "Dolch" + digit))
                return true;
    return false;
}

SACRED_TEST_DATA(loot_name_and_colour_follow_the_quality) {
    const GameData& g = data(game_dir);
    const LootTables lt(g);
    Random r(77);
    int wrong_colour = 0, wrong_name = 0, named = 0;
    std::set<std::string> names[4];
    for (int i = 0; i < 4000; ++i) {
        const MadeItem m = make_item(lt, r, 1712, 30, Difficulty::Bronze, i % 16);
        const int q = quality_of(m.values);
        const uint32_t colour = hud::item_name_color(carried(m, cat::Weapon), false);
        if (colour != (q >= 12 ? 0xfff0e040u : q >= 5 ? 0xffa0a0ffu : 0xffefefefu)) ++wrong_colour;
        const std::string name = hud::item_name(g, carried(m, cat::Weapon));
        const int band = q < 5 ? 0 : q < 9 ? 1 : q < 13 ? 2 : 3;
        names[band].insert(name);
        if (!dagger_name(g, name, band)) ++wrong_name;
        named += m.name_key ? 1 : 0;
    }
    std::printf("     daggers: %zu, %zu, %zu and %zu names by quality, e.g. \"%s\" and \"%s\"\n", names[0].size(),
                names[1].size(), names[2].size(), names[3].size(), names[0].begin()->c_str(),
                names[3].empty() ? "" : names[3].begin()->c_str());
    check(wrong_colour == 0, "white below 5, blue below 12, yellow above");
    check(wrong_name == 0 && named > 3000, "the name is one of the band of the quality");
    check(!names[3].empty() && names[0].count(*names[3].begin()) == 0, "a great dagger is called otherwise");
}

SACRED_TEST_DATA(loot_merchant_key_has_effect) {
    const GameData& g = data(game_dir);
    const LootTables lt(g);
    double quality[2] = {};
    int count[2] = {};
    for (int rich = 0; rich < 2; ++rich)
        for (uint32_t seed = 1; seed <= 12; ++seed) {
            Random r(seed);
            ShopHero hero;
            hero.hero_class = kGladiator;
            hero.level = 40;
            if (rich) hero.skills.push_back({kSkillTrading, 120});
            ShopStock stock;
            stock.visit(seed, 40, lt, r, hero);
            for (int p = 0; p < kShopPages; ++p)
                for (const ShopItem& it : stock.page(p).items) {
                    if (it.category == cat::Potion || it.category == cat::Rune) continue;
                    quality[rich] += quality_of(it.values);
                    ++count[rich];
                }
        }
    for (int i = 0; i < 2; ++i) quality[i] /= count[i];
    std::printf("     goods: quality %.2f without trading (%d), %.2f with 120 (%d)\n", quality[0], count[0], quality[1],
                count[1]);
    check(count[0] > 50 && count[1] > 50 && quality[1] > quality[0] + 1, "trading brings better goods");
}

SACRED_TEST_DATA(loot_chest_items_have_a_quality) {
    const GameData& g = data(game_dir);
    const LootTables lt(g);
    interact::ChestContext c;
    c.hero_level = 30;
    interact::FillOrder order, best;
    order.has_value = best.has_value = true;
    order.value = best.value = 50000;
    best.key15 = true;
    double quality[2] = {};
    int count[2] = {}, empty = 0;
    for (int i = 0; i < 2; ++i)
        for (uint32_t seed = 1; seed < 400; ++seed) {
            Random r(seed);
            for (const interact::LootItem& it : fill_chest(lt, r, i ? best : order, {}, c)) {
                if (!it.made) continue;
                ++count[i];
                quality[i] += quality_of(it.values);
                empty += empty_bonus(it.values) ? 1 : 0;
            }
        }
    for (int i = 0; i < 2; ++i) quality[i] /= count[i];
    std::printf("     chests: quality %.2f (%d), with the key 15 %.2f (%d)\n", quality[0], count[0], quality[1],
                count[1]);
    check(empty == 0 && quality[1] > 10 && quality[0] < quality[1], "the key of the chest decides");
}

// Quality, sockets, bonuses, conditions and the name survive the save format, which the shared chest uses too.
SACRED_TEST_DATA(loot_quality_survives_the_save) {
    const GameData& g = data(game_dir);
    const LootTables lt(g);
    Random r(3);
    int wrong = 0;
    for (int i = 0; i < 500; ++i) {
        const int category = kCategories[size_t(i) % kCategories.size()];
        const game::InventoryItem it =
            carried(make_item(lt, r, any_type(lt, r, category), 40, Difficulty::Gold, 14), category);
        game::SaveWriter w;
        game::write_item(w, it);
        const std::vector<uint8_t> bytes = w.data();
        game::SaveReader in(ByteView(bytes.data(), bytes.size()));
        const game::InventoryItem back = game::read_item(in);
        game::SaveWriter again;
        game::write_item(again, back);
        if (again.data() != bytes || back.name_key != it.name_key || back.values.flags != it.values.flags ||
            bonuses_of(back.values) != bonuses_of(it.values))
            ++wrong;
        game::SharedChest chest, loaded;
        chest.add(it);
        const std::vector<uint8_t> file = chest.encode();
        std::string err;
        if (!loaded.decode(ByteView(file.data(), file.size()), &err) || loaded.items().size() != 1 ||
            loaded.items()[0].item.name_key != it.name_key || loaded.items()[0].item.values.flags != it.values.flags ||
            loaded.encode() != file)
            ++wrong;
    }
    check(wrong == 0, "500 items of the best key come back from the save and from the shared chest as they were");
}
