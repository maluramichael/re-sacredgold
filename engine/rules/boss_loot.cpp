#include "rules/boss_loot.h"

#include <algorithm>

#include "gamedata/gamedata.h"
#include "rules/character.h"
#include "rules/item_rules.h"
#include "rules/item_sets.h"

namespace sacred::rules {

namespace {

// Balance.bin, i32: the bonus of each kind of boss.
constexpr uint32_t kBonusBigDemon = 0x1224, kBonusDragon = 0x1228, kBonusIce = 0x122C, kBonusUndead = 0x1230;
constexpr uint32_t kBonusIce03 = 0x1234, kBonusLoromir = 0x1238, kBonusSirithcam = 0x123C, kBonusSwamp02 = 0x1240;
constexpr uint32_t kBonusMedusa = 0x1244, kBonusGiantSpider = 0x124C;
constexpr uint32_t kBonusUnnamed = 0x1248;  // without a name in the original
constexpr int kGoldPiles = 8;
constexpr uint32_t kGoldPile = 5133;
constexpr int kFirstHeroSet = 33, kLastHeroSet = 38;  // named in the place of a hero's own unique

// Eight piles of gold and up to two items with a key from lo to hi, made up to jitter levels above the creature. The
// chance (per mille) halves after an item and doubles without one, the keys halve for the second round.
struct Treasure {
    int chance = 0, lo = 0, hi = 0, jitter = 0;
};

struct TypeChoice {
    int category = 0, quality = 0;
    bool own_class = false, skip_record_levels = false;
};

// A boss that raises the bonus, gives more calls and leaves a treasure. A chance of 0 stands for no treasure.
struct BossRow {
    uint32_t type = 0;
    uint32_t bonus = 0;
    int more_lo = 0, more_hi = 0;
    Treasure treasure;
};
constexpr BossRow kBosses[] = {
    {52, kBonusDragon, 2, 3, {500, 12, 14, 2}},
    {53, kBonusBigDemon, 3, 4, {750, 12, 14, 10}},
    {55, kBonusGiantSpider, 0, 0, {}},
    {74, kBonusIce, 3, 4, {500, 12, 14, 2}},
    {88, kBonusUndead, 3, 4, {500, 12, 14, 2}},
    {94, kBonusDragon, 3, 4, {250, 12, 14, 2}},
    {100, kBonusIce03, 3, 4, {500, 12, 14, 2}},
    {101, kBonusLoromir, 3, 4, {500, 12, 14, 2}},
    {102, kBonusSirithcam, 3, 4, {500, 12, 14, 2}},
    {103, kBonusSwamp02, 3, 4, {500, 12, 14, 2}},
    {136, kBonusMedusa, 0, 0, {}},
    {144, kBonusDragon, 2, 3, {500, 12, 14, 2}},
    {185, kBonusDragon, 2, 3, {1000, 12, 14, 2}},
    {247, kBonusUnnamed, 1, 2, {}},
    {250, kBonusDragon, 2, 3, {1000, 12, 14, 2}},
    {251, kBonusDragon, 2, 3, {1000, 12, 14, 2}},
    {252, kBonusDragon, 2, 3, {1000, 12, 14, 2}},
    {336, kBonusMedusa, 2, 3, {}},
    {338, kBonusMedusa, 2, 3, {}},
    {348, kBonusDragon, 2, 3, {500, 12, 14, 2}},
    {354, kBonusUnnamed, 1, 2, {}},
};

// The unique each hero type gets where a set of 33 to 38 is drawn.
uint32_t unique_of_hero(int hero_type) {
    static const uint32_t types[9] = {7921, 7920, 7924, 7923, 7922, 7925, 7925, 7926, 7927};
    return hero_type >= 1 && hero_type <= 9 ? types[hero_type - 1] : 0;
}

class BossLoot {
public:
    BossLoot(const LootTables& t, Random& r, const DropContext& c, std::vector<DropItem>& out)
        : t_(t), r_(r), c_(c), out_(out) {}

    void treasure(Treasure left);
    void doll();
    void set_piece();
    void treasures();

private:
    void leave(uint32_t type) {
        if (type) out_.push_back(forced_item(t_, type, c_.creature_level, c_.difficulty));
    }
    uint32_t choose(const TypeChoice& wanted);

    const LootTables& t_;
    Random& r_;
    const DropContext& c_;
    std::vector<DropItem>& out_;
};

uint32_t BossLoot::choose(const TypeChoice& wanted) {
    RequirementInput who;
    who.hero_class = c_.hero_class;
    who.level = c_.hero_level;
    who.skills = c_.hero_skills;
    return pick_type(t_, r_, wanted.category, c_.creature_level, wanted.quality, c_.hero_class, wanted.own_class,
                     wanted.skip_record_levels, &who);
}

void BossLoot::treasure(Treasure left) {
    static const int categories[] = {5, 5, 5, 5, 5, 6, 13, 17, 18, 19, 21, 22, 23, 24, 25, 20, 20, 8, 8};
    for (int i = 0; i < kGoldPiles; ++i) {
        DropItem gold;
        gold.kind = DropItem::Gold;
        gold.type = kGoldPile;
        gold.gold = gold_amount(t_.balance(), r_, c_.creature_level);
        out_.push_back(gold);
    }
    for (int round = 0; round < 2; ++round) {
        if (r_.below(1000) < left.chance) {
            left.chance /= 2;
            const bool skip_record_levels = r_.below(3) != 0;
            const bool own_class = r_.below(2) == 0;
            const int category = categories[r_.below(int(std::size(categories)))];
            if (const uint32_t type = choose({category, left.hi, own_class, skip_record_levels})) {
                roll_unread_argument(r_);
                DropItem d;
                d.type = type;
                d.category = d.rolled_category = category;
                const int key = r_.roll(left.lo, left.hi);
                d.quality_key = 16 - key;
                d.level = c_.creature_level + (left.jitter ? r_.below(left.jitter + 1) : 0);
                const MadeItem made = make_item(t_, r_, type, d.level, c_.difficulty, key);
                d.values = made.values;
                d.name_key = made.name_key;
                out_.push_back(d);
            }
        } else {
            left.chance *= 2;
        }
        left.lo = std::max(1, left.lo / 2);
        left.hi = std::max(1, left.hi / 2);
    }
}

// One doll in the whole world, from one kill in 26.
void BossLoot::doll() {
    if (r_.roll(0, 25) == 0 && !c_.doll_exists) leave(kVoodooDoll);
}

void BossLoot::set_piece() {
    const std::vector<int>& sets = t_.sets().sets();
    if (sets.size() < 2) return;
    const int set = r_.roll(1, int(sets.size()) - 1);
    if (set >= kFirstHeroSet && set <= kLastHeroSet) {
        leave(unique_of_hero(c_.player_kill ? c_.hero_class : r_.roll(1, 9)));
        return;
    }
    const std::vector<uint32_t>& pieces = t_.sets().pieces(set);
    if (!pieces.empty()) leave(pieces[size_t(r_.roll(0, int(pieces.size()) - 1))]);
}

// Six treasures, each with better keys, and in one case of three a unique.
void BossLoot::treasures() {
    for (const int key : {6, 9, 11, 12, 13, 14}) treasure({1000, key, std::min(key + r_.roll(1, 2), 14), 25});
    if (r_.roll(0, 99) >= 33) return;
    static const int categories[] = {5, 5, 5, 5, 5, 5, 5, 6, 13, 17, 18, 19, 21, 22, 23, 24, 25, 8, 8, 8, 20, 20};
    const bool own_class = r_.roll(0, 1) == 0;
    const int category = categories[r_.roll(0, int(std::size(categories)) - 1)];
    const std::vector<uint32_t> uniques = uniques_like(t_, choose({category, 15, own_class}), c_.hero_level);
    if (!uniques.empty()) leave(uniques[size_t(r_.roll(0, int(uniques.size()) - 1))]);
}

}  // namespace

void roll_boss_loot(const LootTables& t, Random& r, const DropContext& c, BossChange& change) {
    const Balance b = t.balance();
    BossLoot loot(t, r, c, change.out);
    for (const BossRow& row : kBosses) {
        if (row.type != c.creature_type) continue;
        change.bonus += b.i(row.bonus);
        change.calls += r.roll(row.more_lo, row.more_hi);
        if (row.treasure.chance > 0) loot.treasure(row.treasure);
    }
    switch (c.creature_type) {
        case 136:
        case 137:
            loot.doll();
            break;
        case 145:  // as if it were no boss
            change.calls = b.i(bal::WurfAnzahl);
            change.bonus -= b.i(bal::ITBonusBoss);
            break;
        case 182:
            change.calls = 0;
            loot.set_piece();
            break;
        case 183:
            change.calls = 0;
            loot.treasures();
            break;
        default:
            break;
    }
}

}  // namespace sacred::rules
