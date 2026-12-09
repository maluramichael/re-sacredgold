#include "rules/item_compare.h"

#include <cmath>

#include "gamedata/weapons.h"

namespace sacred::rules {
namespace {

// Eine Seite des Vergleichs: die Summen über ihre Gegenstände, so gerechnet, wie der Tooltip es zeigt.
struct Side {
    int damage_min = 0, damage_max = 0;  // mit den Faktoren, je Art abgeschnitten
    int protection = 0;                  // Summe der Widerstände, ohne Waffen
    int attack = 0, defense = 0;
    int kind_min[4] = {}, kind_max[4] = {};
    int resist[4] = {};
};

Side sum_side(const std::vector<const CompareItem*>& items, const std::array<float, 4>& factor) {
    Side s;
    for (const CompareItem* it : items) {
        if (!it || !it->values) continue;
        const ItemValues& v = *it->values;
        int prot = 0;
        for (size_t k = 0; k < 4; ++k) {
            s.damage_min += int(std::floor(float(v.damage_min[k]) * factor[k]));
            s.damage_max += int(std::floor(float(v.damage_max[k]) * factor[k]));
            s.kind_min[k] += v.damage_min[k];
            s.kind_max[k] += v.damage_max[k];
            s.resist[k] += v.resist[k];
            prot += v.resist[k];
        }
        if (it->category != cat::Weapon) s.protection += prot;
        s.attack += v.attack;
        s.defense += v.defense;
    }
    return s;
}

// Spanne eines Werts (bei Werten ohne Spanne lo = hi).
struct Span {
    int lo = 0, hi = 0;
};
Span one(int v) {
    return {v, v};
}

StatDelta delta(CompareStat stat, int kind, Span mine, Span worn) {
    StatDelta d;
    d.stat = stat;
    d.kind = kind;
    d.mine_min = mine.lo, d.mine_max = mine.hi;
    d.worn_min = worn.lo, d.worn_max = worn.hi;
    const int exact = (mine.lo + mine.hi) - (worn.lo + worn.hi);  // doppelter Unterschied der Mitten
    d.verdict = exact > 0 ? Verdict::Better : exact < 0 ? Verdict::Worse : Verdict::Equal;
    d.diff = exact > 0 ? (exact + 1) / 2 : -((-exact + 1) / 2);
    return d;
}

void add_if_any(std::vector<StatDelta>& out, const StatDelta& d) {
    if (d.mine_min || d.mine_max || d.worn_min || d.worn_max) out.push_back(d);
}

// Plätze, die der Gegenstand in slot frei macht (HeroInventory::clear_other_hand): rechts zweihändig nimmt die linke
// Hand mit, links nimmt eine zweihändige Waffe rechts mit.
std::vector<int> vacated(int slot, const CompareItem& item, const WornItems& worn) {
    std::vector<int> out;
    if (worn[size_t(slot)]) out.push_back(slot);
    int other = -1;
    if (slot == kRightHand && two_handed(item.weapon_kind, item.type)) other = kLeftHand;
    const CompareItem* right = worn[size_t(kRightHand)];
    if (slot == kLeftHand && right && two_handed(right->weapon_kind, right->type)) other = kRightHand;
    if (other >= 0 && worn[size_t(other)]) out.push_back(other);
    return out;
}

uint32_t worth_of(const std::vector<int>& slots, const WornItems& worn) {
    uint32_t sum = 0;
    for (const int s : slots) sum += worn[size_t(s)]->worth;
    return sum;
}

}  // namespace

SlotChoice compare_slot(int hero_class, const CompareItem& item, const WornItems& worn) {
    SlotChoice best;
    uint32_t best_worth = 0;
    for (int s = 0; s < kEquipSlots; ++s) {
        if (s == kHorse || !class_has_slot(hero_class, s) ||
            !slot_accepts(s, item.category, item.type, item.weapon_kind))
            continue;
        const std::vector<int> gone = vacated(s, item, worn);
        if (gone.empty()) {  // frei: der erste freie Platz gilt (wie HeroInventory::slot_for)
            SlotChoice c;
            c.slot = s, c.free = true;
            return c;
        }
        const uint32_t w = worth_of(gone, worn);
        if (best.slot < 0 || w < best_worth) {
            best.slot = s;
            best.replaced = gone;
            best_worth = w;
        }
    }
    return best;
}

std::vector<StatDelta> compare_values(const CompareItem& item, const std::vector<const CompareItem*>& worn,
                                      const std::array<float, 4>& damage_factor) {
    const Side a = sum_side({&item}, damage_factor), b = sum_side(worn, damage_factor);
    std::vector<StatDelta> out;
    add_if_any(out, delta(CompareStat::Damage, 0, {a.damage_min, a.damage_max}, {b.damage_min, b.damage_max}));
    add_if_any(out, delta(CompareStat::Protection, 0, one(a.protection), one(b.protection)));
    add_if_any(out, delta(CompareStat::Attack, 0, one(a.attack), one(b.attack)));
    add_if_any(out, delta(CompareStat::Defense, 0, one(a.defense), one(b.defense)));
    for (int k = 1; k < 4; ++k)  // die physische Art steckt im Schaden
        add_if_any(out,
                   delta(CompareStat::DamageKind, k, {a.kind_min[k], a.kind_max[k]}, {b.kind_min[k], b.kind_max[k]}));
    for (int k = 0; k < 4; ++k) add_if_any(out, delta(CompareStat::Resist, k, one(a.resist[k]), one(b.resist[k])));
    return out;
}

Comparison compare_to_worn(int hero_class, const CompareItem& item, const WornItems& worn,
                           const std::array<float, 4>& damage_factor) {
    Comparison c;
    if (!item.values) return c;
    c.choice = compare_slot(hero_class, item, worn);
    if (c.choice.slot < 0 || c.choice.free) return c;
    std::vector<const CompareItem*> set;
    set.reserve(c.choice.replaced.size());
    for (const int s : c.choice.replaced) set.push_back(worn[size_t(s)]);
    c.stats = compare_values(item, set, damage_factor);
    c.valid = true;
    return c;
}

bool compare_tooltip_active(bool setting, bool original_mode) {
    return setting && !original_mode;
}

}  // namespace sacred::rules
