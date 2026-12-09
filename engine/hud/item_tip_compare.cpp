// Zeilen des Gegenstandsvergleichs im Tooltip (hud_text.h, rules/item_compare.h, Karte 3346).
#include "game/hero_character.h"
#include "gamedata/gamedata.h"
#include "hud/hud_text.h"
#include "rules/balance.h"
#include "rules/item_compare.h"

namespace sacred::hud {
namespace {

constexpr uint32_t kBetter = 0xff30ff30u, kWorse = 0xffff4040u, kEqual = 0xffafafafu;
const char* const kResistKey[4] = {"INVENTAR_RES_PHYSICAL", "INVENTAR_RES_FIRE", "INVENTAR_RES_MAGIC",
                                   "INVENTAR_RES_POISON"};

rules::CompareItem compare_item(const rules::Balance& b, const game::InventoryItem& it) {
    rules::CompareItem c;
    c.type = it.type;
    c.category = it.category;
    c.weapon_kind = it.weapon_kind;
    c.values = &it.values;
    c.worth = rules::item_worth(b, it.values, it.category);
    return c;
}

// Wort des Werts wie in den Zeilen des Tooltips (Schaden 1176, Schutz 1177, A 1074, D 1075, Art 1078 + k).
std::string stat_label(const GameData& gd, const rules::StatDelta& d) {
    using S = rules::CompareStat;
    switch (d.stat) {
        case S::Damage:
            return res_text(gd, 1176);
        case S::Protection:
            return res_text(gd, 1177);
        case S::Attack:
            return res_text(gd, 1074);
        case S::Defense:
            return res_text(gd, 1075);
        case S::DamageKind:
            return res_text(gd, uint32_t(1078 + d.kind));
        case S::Resist:
            return gd.texts.text_by_name(kResistKey[d.kind]);
    }
    return std::string();
}

std::string span(int lo, int hi) {
    return lo == hi ? std::to_string(hi) : std::to_string(lo) + "-" + std::to_string(hi);
}

// "Schaden: +4 (10-14)": Unterschied und, in Klammern, der Wert des getragenen Gegenstands.
TipLine stat_line(const GameData& gd, const rules::StatDelta& d) {
    using V = rules::Verdict;
    std::string diff = "=";
    if (d.verdict != V::Equal) diff = (d.diff > 0 ? "+" : "") + std::to_string(d.diff);
    const uint32_t color = d.verdict == V::Better ? kBetter : d.verdict == V::Worse ? kWorse : kEqual;
    return {stat_label(gd, d) + ": " + diff + " (" + span(d.worn_min, d.worn_max) + ")", color};
}

std::string heading(const GameData& gd, const game::HeroCharacter& hero, const std::vector<int>& slots,
                    TipLanguage lang) {
    std::string out = lang == TipLanguage::German ? "Verglichen mit: " : "Compared with: ";
    const game::HeroInventory& inv = hero.inventory();
    bool first = true;
    for (int s : slots) {
        const game::InventoryItem* w = inv.item(inv.equipped(s));
        if (!w) continue;
        out += (first ? "" : ", ") + item_name(gd, *w);
        first = false;
    }
    return out;
}

// Darf der Held den Gegenstand überhaupt anlegen (Klasse, Waffenart)? Sonst gibt es nichts zu vergleichen.
bool usable_by_class(const game::InventoryItem& it, const game::HeroCharacter& hero) {
    const rules::RequirementInput who = hero.requirements();
    if (rules::check_requirements(it.values, who) == rules::RequirementResult::WrongClass) return false;
    return it.category != rules::cat::Weapon || rules::class_may_wield(who.hero_class, it.weapon_kind, it.type);
}

}  // namespace

std::vector<TipLine> compare_lines(const GameData& gd, const game::InventoryItem& it, const game::HeroCharacter& hero,
                                   const TipCompare& mode) {
    std::vector<TipLine> out;
    const game::HeroInventory& inv = hero.inventory();
    // Ein getragener Gegenstand wird mit nichts verglichen (auch nicht mit sich selbst).
    if (!mode.on || (inv.item(it.id) == &it && inv.place_of(it.id) == game::ItemPlace::Equipped)) return out;
    if (!usable_by_class(it, hero)) return out;
    const rules::Balance bal(gd.balance);
    std::vector<rules::CompareItem> mine;  // Speicher der getragenen Gegenstände, WornItems zeigt hinein
    mine.reserve(size_t(rules::kEquipSlots));
    rules::WornItems worn{};
    for (int s = 0; s < rules::kEquipSlots; ++s) {
        const game::InventoryItem* w = inv.item(inv.equipped(s));
        if (!w) continue;
        mine.push_back(compare_item(bal, *w));
        worn[size_t(s)] = &mine.back();
    }
    const rules::Comparison c =
        rules::compare_to_worn(hero.hero_class(), compare_item(bal, it), worn, hero.block().damage_factor);
    if (!c.valid) return out;
    out.push_back({heading(gd, hero, c.choice.replaced, mode.language), kEqual});
    for (const rules::StatDelta& d : c.stats) out.push_back(stat_line(gd, d));
    return out;
}

std::vector<TipLine> item_tooltip_compared(const GameData& gd, const game::InventoryItem& it,
                                           const game::HeroCharacter& hero, const TipCompare& mode,
                                           const uint32_t* price) {
    std::vector<TipLine> out = item_tooltip(gd, it, hero, price);
    const std::vector<TipLine> extra = compare_lines(gd, it, hero, mode);
    out.insert(out.end(), extra.begin(), extra.end());
    return out;
}

}  // namespace sacred::hud
