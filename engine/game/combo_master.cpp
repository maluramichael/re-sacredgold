#include "game/combo_master.h"

#include <algorithm>

#include "game/hero_character.h"
#include "gamedata/gamedata.h"
#include "rules/balance.h"
#include "rules/runes.h"

namespace sacred::game {
namespace {

constexpr uint32_t kFirstRune = 5375, kLastRune = 5782;
constexpr uint32_t kNoRune = 5767;  // the pick of an empty list (0x6D4400)

bool same(const ComboStep& a, const ComboStep& b) {
    return a.art == b.art && a.level == b.level;
}

}  // namespace

void combo_load(const HeroCharacter& hero, ComboBench& b, int combo) {
    b = ComboBench();
    if (combo < 0 || combo >= int(hero.combos().size())) return;
    const HeroCombo& c = hero.combos()[size_t(combo)];
    b.combo = combo;
    for (size_t i = 0; i < b.steps.size(); ++i)
        b.steps[i] = {uint16_t(c.arts[i]), c.arts[i] ? uint16_t(c.levels[i]) : uint16_t(0)};
    b.loaded = b.steps;
}

uint32_t combo_price(const ComboBench& b) {
    uint32_t arts = 0, changed = 0;
    for (size_t i = 0; i < b.steps.size(); ++i) {
        if (!b.steps[i].art) continue;
        ++arts;
        if (!same(b.steps[i], b.loaded[i])) changed += 100u * b.steps[i].level;
    }
    return arts * changed;
}

bool combo_has_art(const ComboBench& b) {
    return std::any_of(b.steps.begin(), b.steps.end(), [](const ComboStep& s) { return s.art != 0; });
}

bool combo_can_press(const HeroCharacter& hero, const ComboBench& b) {
    return b.combo >= 0 && combo_has_art(b) && combo_price(b) <= hero.inventory().gold();
}

bool combo_make(HeroCharacter& hero, ComboBench& b) {
    const uint32_t price = combo_price(b);
    if (!combo_can_press(hero, b) || hero.inventory().held() || hero.inventory().gold() <= price) return false;
    if (!set_combo(hero, b.combo, b.steps)) return false;
    hero.inventory().spend_gold(price);
    b = ComboBench();
    return true;
}

int RuneExchange::count() const {
    return int(std::count_if(slots.begin(), slots.end(), [](const auto& s) { return s.has_value(); }));
}

std::vector<uint32_t> exchange_runes(const GameData& gd, int hero_class) {
    std::vector<uint32_t> out;
    for (uint32_t t = kFirstRune; t <= kLastRune && t < gd.items.size(); ++t) {
        const int art = gd.items[t].rune();
        if (art && (!hero_class || rules::art_kind_for(art, hero_class))) out.push_back(t);
    }
    return out;
}

uint32_t exchange_price(const GameData& gd, const RuneExchange& x) {
    const int n = x.count();
    return n < 2 ? 0u : uint32_t(rules::Balance(gd.balance).i(rules::bal::kLotto, n - 2));
}

bool exchange_can(const HeroCharacter& hero, const RuneExchange& x) {
    return !x.made && x.count() >= 2 && exchange_price(hero.data(), x) <= hero.inventory().gold();
}

uint32_t exchange_choice(const GameData& gd, int hero_class, const RuneExchange& x) {
    const std::vector<uint32_t> list = exchange_runes(gd, hero_class);
    return list.empty() ? 0u : list[size_t(x.chosen) % list.size()];
}

void exchange_turn(const GameData& gd, int hero_class, RuneExchange& x, int step) {
    const int n = int(exchange_runes(gd, hero_class).size());
    if (n > 0) x.chosen = ((x.chosen + step) % n + n) % n;
}

bool exchange_make(HeroCharacter& hero, RuneExchange& x, rules::Random& random) {
    if (!exchange_can(hero, x)) return false;
    const GameData& gd = hero.data();
    const uint32_t price = exchange_price(gd, x);
    uint32_t type = 0;
    if (x.count() == kExchangeSlots) {
        type = exchange_choice(gd, hero.hero_class(), x);
    } else {
        const std::vector<uint32_t> list = exchange_runes(gd, x.count() == 2 ? 0 : hero.hero_class());
        if (!list.empty()) type = list[size_t(random.below(int(list.size())))];
    }
    hero.inventory().spend_gold(price);
    x.made = make_inventory_item(gd, type ? type : kNoRune);
    for (auto& s : x.slots) s.reset();
    return true;
}

}  // namespace sacred::game
