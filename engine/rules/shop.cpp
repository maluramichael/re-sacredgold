#include "rules/shop.h"

#include <algorithm>
#include <cmath>

#include "gamedata/gamedata.h"
#include "rules/item_rules.h"

namespace sacred::rules {
namespace {

// r = rand() mal die float-Konstante 0x890718, damit knapp unter 1.
constexpr double kUnit = 3.0518509447574615e-05;
double unit(Random& r) {
    return double(r.next()) * kUnit;
}
bool coin(Random& r) {
    return (r.next() & 1) != 0;
}

constexpr int kSkillBlades = 7;  // Fertigkeitenliste, aus der der Zwerg nur Schusswaffen bekommt
constexpr int kDwarfClass = 8;
constexpr int kPotionsWanted = 8, kFailedTries = 5;

bool gold_pile(uint32_t type) {
    return type >= 5132 && type <= 5135;
}

bool holds_type(const ShopPage& p, uint32_t type) {
    return std::any_of(p.items.begin(), p.items.end(), [type](const ShopItem& i) { return i.type == type; });
}

int category_of(const LootTables& t, uint32_t type) {
    const GameData& g = t.data();
    return type < g.items.size() ? g.items[type].category() : 0;
}

// Wurf nach Gewicht, in der Reihenfolge der Liste (0x6DA50A, 0x6DA8E2); 0 wenn keiner.
int roll_category(Random& r, const std::vector<ShopCategory>& list) {
    int total = 0;
    for (const ShopCategory& c : list) total += c.weight;
    const int pick = int(unit(r) * double(total));
    int sum = 0;
    for (const ShopCategory& c : list) {
        sum += c.weight;
        if (pick < sum) return c.category;
    }
    return 0;
}

bool sells_potions(int page) {
    const auto& list = shop_categories(page);
    return std::any_of(list.begin(), list.end(), [](const ShopCategory& c) { return c.category == cat::Potion; });
}

}  // namespace

const std::vector<ShopCategory>& shop_categories(int page) {
    static const std::vector<ShopCategory> pages[kShopPages] = {
        {{5, 100}},
        {{6, 100},
         {13, 60},
         {17, 60},
         {19, 40},
         {21, 40},
         {25, 40},
         {23, 40},
         {18, 50},
         {22, 40},
         {24, 30},
         {29, 20},
         {33, 75}},
        {{8, 50}, {16, 30}, {28, 50}, {20, 70}, {9, 80}, {9, 80}, {9, 80}, {8, 50}, {30, 20}},
    };
    static const std::vector<ShopCategory> none;
    return page >= 0 && page < kShopPages ? pages[page] : none;
}

int shop_page_of(int category) {
    if (category == 0) return -1;
    for (int p = 0; p < kShopPages; ++p)
        for (const ShopCategory& c : shop_categories(p))
            if (c.category == category) return p;
    return category == cat::Rune || category == 7 || category == 15 ? 2 : -1;
}

const ShopItem* ShopPage::find(uint32_t id) const {
    for (const ShopItem& i : items)
        if (i.id == id) return &i;
    return nullptr;
}

const ShopItem* ShopPage::at(int x, int y) const {
    const uint32_t id = grid.at(x, y);
    return id ? find(id) : nullptr;
}

int ShopHero::skill(int id) const {
    for (const auto& s : skills)
        if (s.first == id) return s.second;
    return 0;
}

std::pair<int, int> shop_quality_keys(int trading, int hero_level) {
    const float x = float(trading) / (float(hero_level) + 1.0f) * 10.5f;
    int lo = int((x + 2.0f) * 0.25f);
    const int hi = int(std::min(x, 10.0f) + 2.0f);
    if (lo >= hi) lo = hi - 1;
    return {lo, hi};
}

uint32_t ShopStock::add(int page, ShopItem item, const LootTables& tables) {
    if (page < 0 || page >= kShopPages || !item.type) return 0;
    ShopPage& p = pages_[page];
    const ItemFootprint size = item_footprint(item.type, item.category, tables.data().weapons.find(item.type));
    item.id = next_id_;
    if (!p.grid.add(item.id, size)) return 0;
    ++next_id_;
    p.items.push_back(std::move(item));
    return p.items.back().id;
}

bool ShopStock::restore_item(int page, ShopItem item, int x, int y, const LootTables& tables) {
    if (page < 0 || page >= kShopPages || !item.id) return false;
    ShopPage& p = pages_[page];
    const ItemFootprint size = item_footprint(item.type, item.category, tables.data().weapons.find(item.type));
    if (!p.grid.place(item.id, x, y, size)) return false;
    next_id_ = std::max(next_id_, item.id + 1);
    p.items.push_back(std::move(item));
    return true;
}

bool ShopStock::remove(int page, uint32_t id, ShopItem* out) {
    if (page < 0 || page >= kShopPages) return false;
    ShopPage& p = pages_[page];
    for (auto it = p.items.begin(); it != p.items.end(); ++it) {
        if (it->id != id) continue;
        if (out) *out = std::move(*it);
        p.items.erase(it);
        p.grid.remove(id);
        return true;
    }
    return false;
}

void ShopStock::clear() {
    for (ShopPage& p : pages_) p = ShopPage();
    merchant_ = 0;
    level_ = 1;
    next_id_ = 1;
}

bool ShopStock::stock(int page, uint32_t type, const LootTables& tables, Random& r, const ShopHero& hero, int key) {
    if (!type) return false;
    ShopItem item;
    item.type = type;
    item.category = category_of(tables, type);
    if (const WeaponRecord* w = tables.data().weapons.find(type))
        item.values = w->values;
    else
        item.values.type = type;
    const uint32_t id = add(page, item, tables);
    if (!id) return false;
    // Gold, Tränke und die Kategorien 28, 26, 30, 31 bleiben, wie sie sind (0x6D9EA1 bis 0x6D9F1F).
    const int c = item.category;
    if (gold_pile(type) || c == cat::Potion || c == cat::Rune || c == cat::Upgrade || c == 30 || c == 31) return false;
    // Viertes Argument des Itemmachers (0x6D9F69): gewürfelt, aber ungelesen; die Würfe zählen für die Folge.
    if ((r.next() & 3) == 0 && (r.next() & 3) == 0) r.next();
    // Stufe (0x6D9FCF): in einem von zwei Fällen R(floor(0,98 L), floor(1,1 L)), sonst L; unter 1 wird 1, sonst
    // gilt ein zweiter Wurf.
    const int lo = int(double(hero.level) * double(0.98f)), hi = int(double(hero.level) * double(1.1f));
    const auto level = [&] { return coin(r) ? r.roll(lo, hi) : hero.level; };
    const int level_used = level() < 1 ? 1 : level();
    const MadeItem made = make_item(tables, r, type, level_used, hero.difficulty, key, true);
    pages_[page].items.back().values = made.values;
    pages_[page].items.back().name_key = made.name_key;
    return true;
}

void ShopStock::best_weapon(int page, const LootTables& tables, Random& r, const ShopHero& hero,
                            std::pair<int, int> keys) {
    // Die Listen der Waffenfertigkeiten (Balance.bin, Tabelle 6) in der Reihenfolge ihrer Nummern; die höchste
    // Stufe gewinnt, bei Gleichstand ersetzt die spätere in einem von zwei Fällen (0x6DA573).
    std::vector<const BalanceKeyList*> lists;
    for (const BalanceKeyList& l : tables.data().balance.weapon_skill_items) lists.push_back(&l);
    std::sort(lists.begin(), lists.end(),
              [](const BalanceKeyList* a, const BalanceKeyList* b) { return a->key < b->key; });
    const BalanceKeyList* best = nullptr;
    int best_level = 0;
    for (const BalanceKeyList* l : lists) {
        const int s = hero.skill(int(l->key));
        if (s > best_level || (s == best_level && coin(r))) {
            best = l;
            best_level = s;
        }
    }
    if (!best) return;
    std::vector<uint32_t> types = best->items;
    while (!types.empty()) {
        const size_t i = types.size() > 1 ? size_t(r.below(int(types.size()))) : 0;
        const uint32_t type = types[i];
        const WeaponRecord* w = tables.data().weapons.find(type);
        const bool gun = w && (w->weapon_kind == 13 || w->weapon_kind == 14);
        if (int(best->key) == kSkillBlades && hero.hero_class == kDwarfClass && !gun) {
            types.erase(types.begin() + long(i));
            continue;
        }
        if (!type) return;
        stock(page, type, tables, r, hero, r.roll(keys.first, keys.second));
        return;
    }
}

void ShopStock::fill(int page, int tries, const LootTables& tables, Random& r, const ShopHero& hero) {
    if (page < 0 || page >= kShopPages) return;
    // Zahl der Versuche (0x6DA36F): floor(10 + r (floor(10 + 10 r') + 10 t)), t = min(Händlerstufe / 20, 5).
    const int t = std::min(level_ / 20, 5);
    const int span = int(unit(r) * 10.0 + 10.0) + 10 * t;
    const int rolled = int(unit(r) * double(span) + 10.0);
    if (tries <= 0) tries = rolled;

    const int level = hero.level;
    const int top = level / 3 + 6 + level;
    const std::pair<int, int> keys = shop_quality_keys(hero.skill(kSkillTrading), level);
    const std::vector<ShopCategory>& list = shop_categories(page);

    if (roll_category(r, list) == cat::Weapon) best_weapon(page, tables, r, hero, keys);

    RequirementInput who;
    who.hero_class = hero.hero_class;
    who.level = hero.level;
    who.skills = hero.skills;

    for (int i = 0, failed = 0; i < tries && failed < kFailedTries; ++i) {
        const int category = roll_category(r, list);
        if (category == cat::Rune) continue;
        const int key = r.roll(keys.first, keys.second);
        const int klass = coin(r) ? 0 : hero.hero_class;
        const int item_level = int(unit(r) * double(top - level) + double(level));
        const uint32_t type = choose_item_type(tables, r, category, item_level, key, klass, &who);
        if (gold_pile(type) || (type && holds_type(pages_[page], type))) continue;
        if (!stock(page, type, tables, r, hero, key)) ++failed;
    }
}

int ShopStock::thin(int page, Random& r) {
    // 0x6D9C94: floor(5 r) Zellen, jede eine Spalte floor(16 r) und Zeile floor(9 r).
    const int cells = int(unit(r) * 5.0);
    int gone = 0;
    for (int i = 0; i < cells; ++i) {
        const int x = int(unit(r) * double(kShopWidth)), y = int(unit(r) * double(kShopHeight));
        if (const ShopItem* it = pages_[page].at(x, y)) gone += remove(page, it->id) ? 1 : 0;
    }
    return gone;
}

void ShopStock::potions(int page, const LootTables& tables, Random& r, const ShopHero& hero) {
    if (!sells_potions(page)) return;
    const auto have = std::count_if(pages_[page].items.begin(), pages_[page].items.end(),
                                    [](const ShopItem& i) { return i.category == cat::Potion; });
    if (have >= kPotionsWanted) return;
    const int more = int(unit(r) * 12.0 + 4.0);
    for (int i = 0; i < more; ++i) stock(page, roll_potion(r, hero.difficulty, 2), tables, r, hero, 0);
}

void ShopStock::visit(uint64_t key, int merchant_level, const LootTables& tables, Random& r, const ShopHero& hero) {
    const bool same = key == merchant_;
    merchant_ = key;
    level_ = std::max(1, merchant_level);
    for (int p = 0; p < kShopPages; ++p) {
        if (!same) {
            pages_[p] = ShopPage();
            fill(p, 0, tables, r, hero);
        } else if (coin(r)) {
            const int gone = thin(p, r);
            if (gone) fill(p, r.roll(1, 2 * gone), tables, r, hero);
        }
        potions(p, tables, r, hero);
    }
}

}  // namespace sacred::rules
