#include "interact/chest_fill.h"

#include <algorithm>
#include <cmath>

#include "gamedata/gamedata.h"
#include "rules/balance.h"

namespace sacred::interact {
namespace {

// Kategorien des Laufs (OpenSacred docs/re/containers.md "The contents", Schritt 3).
const int kArmourCats[] = {6, 13, 17, 18, 19, 21, 22, 23, 24, 25};
const int kJewelCats[] = {7, 8, 9, 15, 16, 20, 29, 30, 31};
constexpr int kWeaponCat = 5;
constexpr int kRuneCat = 28;

int category_of(const GameData& g, uint32_t type) {
    return type < g.items.size() ? int(g.items[type].category()) : 0;
}

uint32_t pick_candidate(const rules::LootTables& t, rules::Random& r, int category, int level) {
    const auto& list = t.candidates(category);
    std::vector<uint32_t> ok;
    for (const rules::LootCandidate& c : list)
        if (c.min_level <= level) ok.push_back(c.type);
    if (ok.empty()) return 0;
    return ok[size_t(r.below(int(ok.size())))];
}

int roll_run_category(rules::Random& r, const SpawnItemBalance& b) {
    for (int guard = 0; guard < 64; ++guard) {
        if (r.roll(0, 100) < b.b[4]) return kWeaponCat;
        if (r.roll(0, 100) < b.b[5]) return kArmourCats[r.below(int(sizeof(kArmourCats) / sizeof(int)))];
        if (r.roll(0, 100) < b.b[6]) return kRuneCat;
        if (r.roll(0, 100) < b.b[7]) return kJewelCats[r.below(int(sizeof(kJewelCats) / sizeof(int)))];
    }
    return kWeaponCat;
}

}  // namespace

bool is_gold_type(uint32_t type) {
    return type >= 5132 && type <= 5135;
}

void read_fill_record(const script::Record& rec, rules::Random& r, FillOrder& o) {
    for (const script::Operand& op : rec.operands) {
        switch (op.tag) {
            case 0x02:
                o.types.push_back(uint32_t(op.v[0]));
                break;
            case 0x53: {
                const int v = op.v[0];
                o.has_value = true;
                o.value = v + r.roll(0, v / 10 + 1);
                break;
            }
            case 0x57:
                o.random_items += op.v[0];
                break;
            case 0x86:
                o.books += op.v[0];
                break;
            case 0x9E:
                o.key15 = true;
                break;
            default:
                break;
        }
    }
}

uint32_t chest_seed(const ChestContext& c) {
    return uint32_t(c.hero_class) + c.hero_id + uint32_t(c.hero_experience) + uint32_t(c.x) + uint32_t(c.y) +
           c.chest_id;
}

LootItem make_loot_item(const rules::LootTables& t, rules::Random& r, uint32_t type, int level, rules::Difficulty d,
                        int key) {
    const GameData& g = t.data();
    LootItem it;
    it.type = type;
    it.category = category_of(g, type);
    it.level = level;
    if (const WeaponRecord* w = g.weapons.find(type)) it.values = w->values;
    it.values.type = type;
    if (is_gold_type(type)) {
        it.gold = int(std::max<uint32_t>(1, it.values.price));  // Haufen als T: sein Preis ist die Menge
        return it;
    }
    const rules::MadeItem m = rules::make_item(t, r, type, level, d, key);
    it.made = m.made;
    it.values = m.values;
    it.name_key = m.name_key;
    it.level = m.make_level;
    return it;
}

std::vector<LootItem> fill_chest(const rules::LootTables& t, rules::Random& r, const FillOrder& o,
                                 const SpawnItemBalance& b, const ChestContext& c) {
    std::vector<LootItem> out;
    const GameData& g = t.data();
    const rules::Balance bal = t.balance();
    // Everything in a chest is made with a rolled key of at most 11 (0x5D57C0), only the run may ask for 15.
    const auto make = [&](uint32_t type, int level, bool best = false) {
        const int key = best ? 15 : rules::maker_key(rules::roll_chest_key(bal, r, c.luck, c.fight_minutes), 11);
        r.next();  // an argument the maker never reads
        return make_loot_item(t, r, type, level, c.difficulty, key);
    };
    int v = o.value;
    if (!o.has_value && o.books == 0 && o.types.empty()) v = c.hero_level * 800;  // Schritt 1
    if (v > 0) {
        if (r.roll(0, 100) <= b.b[0]) {
            // Schritt 2: nichts (Schreine und Gräber erwecken im Original eine Kreatur, hier nicht).
        } else {
            // Schritt 3: Lauf der Gegenstände.
            bool gold = true;
            for (int guard = 0; guard < 32 && r.roll(0, 100) >= b.b[1]; ++guard) {
                const int cat = roll_run_category(r, b);
                const int level = c.hero_level + (r.roll(0, 100) < b.b[3] ? 1 + r.below(2) : 0);
                const uint32_t type = pick_candidate(t, r, cat, level);
                if (!type) continue;
                LootItem it = make(type, level, o.key15);
                v -= int(it.values.price) + 8;
                out.push_back(it);
                if (v <= 0) {
                    gold = false;
                    break;
                }
            }
            // Schritt 4: Gold nach GoldProLevel und Heldenstufe.
            if (gold) {
                const float a = bal.valid() ? float(bal.i(rules::bal::GoldProLevelA)) : 20.0f;
                const float bb = bal.valid() ? float(bal.i(rules::bal::GoldProLevelB)) : 2000.0f;
                const int gl = int(a + (bb - a) * float(c.hero_level) / 100.0f);
                LootItem it;
                it.type = v < 10000 ? 5132u : v < 100000 ? 5133u : v < 1000000 ? 5134u : 5135u;
                it.category = category_of(g, it.type);
                it.gold = (std::max)(1, r.roll(gl / 2, gl + gl / 2));
                it.values.type = it.type;
                out.push_back(it);
            }
        }
    }
    // Schritt 5: Bücher.
    for (int i = 0; i < o.books; ++i) {
        uint32_t type = 4100u + uint32_t(r.roll(0, 202));
        if (r.below(3) == 0) type = 4613u + uint32_t(r.roll(0, 26));
        if (r.below(91) == 0) type = 5150u + uint32_t(r.roll(0, 10));
        if (type >= g.items.size() || !g.items[type].used) continue;
        out.push_back(make(type, c.hero_level));
    }
    // Schritt 6: die genannten Typen.
    for (uint32_t type : o.types)
        if (type > 0 && type < g.items.size() && g.items[type].used) out.push_back(make(type, c.hero_level));
    // Schritt 7: zufällige Gegenstände.
    for (int i = 0; i < o.random_items; ++i) {
        const int cat = roll_run_category(r, b);
        const int level = (std::max)(1, int(float(r.next()) / 32768.0f * float(c.hero_level - 1) + 1.0f));
        const uint32_t type = pick_candidate(t, r, cat, level);
        if (type) out.push_back(make(type, level));
    }
    return out;
}

}  // namespace sacred::interact
