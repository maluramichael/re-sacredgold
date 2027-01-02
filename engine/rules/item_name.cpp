#include "rules/item_name.h"

#include <algorithm>
#include <string>

#include "gamedata/gamedata.h"
#include "rules/balance.h"
#include "rules/item_quality.h"
#include "rules/item_rules.h"

namespace sacred::rules {

namespace {

constexpr int kSlots = 8;
constexpr int kSword = 0, kTwoHandedSword = 4, kAxe = 5, kTwoHandedAxe = 6;
constexpr int kGloveFamily = 27, kStaffFamily = 24, kCannonFamily = 32;
constexpr int kMostDigit = 5;
constexpr uint32_t kFirstStaffName = 2650;

// The generic names (0x949930); the composed ones use the same words.
constexpr const char* kWords[] = {"Schwert",     "Dolch",    "Degen",    "Saebel",     "2HSchwert",    "Axt",
                                  "2HAxt",       "Schild",   "Bogen",    "Armbrust",   "Klingenwaffe", "Kettenwaffe",
                                  "Peitsche",    "Ruestung", "Ring",     "Amulett",    "Helm",         "Armschiene",
                                  "Beinschiene", "Guertel",  "Schulter", "Speer",      "Keule",        "Stab",
                                  "Magierstab",  "Zaumzeug", "Schuhe",   "Handschuhe", "Fluegel",      "Item",
                                  "Pistole",     "Muskete",  "Rucksack"};
constexpr int kWordCount = int(sizeof(kWords) / sizeof(kWords[0]));

uint32_t key_of(const GameData& g, const std::string& name) {
    const uint32_t id = sacred_hash(name) & 0x7FFFFFFFu;
    return g.texts.text(id).empty() ? 0 : id | 0x80000000u;
}

// The type at the top of a derived one, 0 where the chain breaks off.
uint32_t root_type(const WeaponTable& weapons, uint32_t type) {
    for (int hop = 0; hop < 6 && ((type >= 2000 && type <= 2999) || (type >= 6500 && type <= 7999)); ++hop) {
        const WeaponRecord* w = weapons.find(type);
        if (!w || !w->parent) return 0;
        type = w->parent;
    }
    return type;
}

// The family of a weapon whose template names none (creatures' weapons), by its kind; -1 without one.
int family_by_kind(const GameData& g, uint32_t root, int weapon_kind) {
    const std::string name = root < g.items.size() ? g.items[root].name() : std::string();
    const auto has = [&name](const char* word) { return name.find(word) != std::string::npos; };
    const bool two_handed = weapon_kind == 2;
    switch (weapon_kind) {
        case 1:
        case 2:
            if (has("SCHWERT") || has("SWORD")) return two_handed ? kTwoHandedSword : kSword;
            return has("AXT") || has("AXE") ? (two_handed ? kTwoHandedAxe : kAxe) : -1;
        case 3:
            return 6;
        case 4:
            return 23;
        case 5:
            return 1;
        case 7:
            return 8;
        case 9:
            return 11;
        case 10:
            return 10;
        case 11:
            return 12;
        case 12:
            return 9;
        case 13:
            return 30;
        case 14:
            return 31;
        default:
            return -1;
    }
}

const char* quality_word(int quality) {
    return quality < 5 ? "st_" : quality < 9 ? "kl_" : quality < 13 ? "mi_" : "gr_";
}

struct Element {
    int kind = 0;   // 1 fire, 2 magic, 3 poison
    int share = 0;  // of all four, in per cent
};

template <typename T>
Element leading(const T (&a)[kDamageKinds]) {
    int best = 1;
    for (int k = 2; k < kDamageKinds; ++k)
        if (a[k] > a[best]) best = k;
    for (int k = 1; k < kDamageKinds; ++k)
        if (a[best] <= 0 || (k != best && a[k] == a[best])) return {};
    return {best, a[best] * 100 / std::max(1, a[0] + a[1] + a[2] + a[3])};
}

const char* element_word(const ItemValues& v) {
    Element e = leading(v.damage_max);
    if (!e.kind) e = leading(v.resist);
    for (int s = 0; s < kSlots && !e.kind; ++s) {
        const uint32_t effect = v.bonus_effect[s] & 0xFFFF;
        if (effect >= 801 && effect <= 808) e = {int(effect - 801) % kDamageKinds, 2 * v.bonus_value[s]};
    }
    if (e.kind == 1 && e.share >= 51) return "fe_";
    if (e.kind == 2 && e.share >= 41) return "ma_";
    if (e.kind == 3 && e.share >= 31) return "gi_";
    return "ph_";
}

// How much of its most a bonus is, in per cent: the better the bonuses, the higher the digit of the name.
int bonus_percent(const Balance& b, const ItemValues& v, int slot, bool jewel) {
    const uint32_t effect = v.bonus_effect[slot] & 0xFFFF;
    float most = 0;
    if (v.bonus_effect[slot] & 0xFF0000)
        most = b.effect_record(effect, 0);
    else if (b.effect_record(effect, 2) < 1e-5f)
        most = b.effect_record(effect, 3);
    if (most <= 0) return 0;
    const float factor = jewel ? b.effect_record(effect, 5) : 1.0f;
    // NOLINTNEXTLINE(bugprone-incorrect-roundings): cut after adding a half like the original, never negative.
    const int p = static_cast<int>(float(v.bonus_value[slot]) * factor * 100.0f / most + 0.5f);
    return (v.bonus_condition[slot] & 0xFF) > 1 ? p / 8 : p;
}

int bonus_digit(const Balance& b, const ItemValues& v, bool jewel) {
    int n = 0;
    for (int s = 0; s < kSlots; ++s) {
        const uint32_t effect = v.bonus_effect[s] & 0xFFFF;
        if (!effect) continue;
        const float weight = bonus_kind(effect) == BonusKind::Special
                                 ? 1.0f
                                 : std::max(0.04f * float(bonus_percent(b, v, s, jewel)) + 0.5f, 1.0f);
        n = static_cast<int>(float(n) + weight);
    }
    return std::min(n, kMostDigit);
}

// A mage's staff is called after the element most of its bonuses serve (0x5C2E50), 0 without one.
uint32_t staff_number(const ItemValues& v) {
    static const uint32_t groups[5][5] = {
        {4, 27, 34, 35, 615}, {2, 16, 25, 26, 616}, {1, 28, 29, 33, 617}, {5, 11, 23, 24, 614}, {7, 30, 31, 32, 618}};
    int count[5] = {};
    for (const uint32_t e : v.bonus_effect)
        for (int i = 0; i < 5; ++i) count[i] += int(std::count(groups[i], groups[i] + 5, e & 0xFFFF));
    const int* best = std::max_element(count, count + 5);
    if (*best == 0 || std::count(count, count + 5, *best) > 1) return 0;
    const uint32_t quality = (v.flags >> 16) & 0xF;
    return kFirstStaffName + 20 * (quality / 4) + 4 * uint32_t(best - count) +
           uint32_t(std::min(std::max(*best - 2, 0), 3));
}

// Gauntlets and mage's staffs keep the name of their type, unless it is a piece of a set or a better one.
uint32_t own_name(const GameData& g, uint32_t root) {
    const WeaponRecord* w = g.weapons.find(root);
    if (!w || w->set_number || ((w->values.flags >> 16) & 0xF) >= 4) return 0;
    return key_of(g, std::to_string(root));
}

uint32_t staff_name(const GameData& g, Random& r, const ItemValues& v) {
    r.next();  // a number the original rolls and never uses
    const uint32_t number = staff_number(v);
    const uint32_t key = number ? key_of(g, std::to_string(number)) : 0;
    return key ? key : key_of(g, "EWT_MAGIERSTAB");
}

// The name with the highest digit up to this one that global.res has, 0 without any.
uint32_t name_with_digit(const GameData& g, Random& r, const std::string& name, int digit) {
    for (int n = digit; n > 0; --n)
        if (const uint32_t key = key_of(g, name + std::to_string(n))) return key;
    if (digit == 0 && (r.next() & 1))
        if (const uint32_t key = key_of(g, name + "1")) return key;
    return key_of(g, name);
}

bool has_word(int family) {
    return family >= 0 && family < kWordCount;
}

}  // namespace

uint32_t made_item_name(const GameData& g, Random& r, const NamedItem& item) {
    const ItemValues& v = item.values;
    const uint32_t root = root_type(g.weapons, v.type);
    if (!root) return 0;
    const bool weapon = item.category == cat::Weapon;
    if ((item.family == kGloveFamily && weapon) || item.family == kStaffFamily)
        if (const uint32_t own = own_name(g, root)) return own;
    if (item.family == kStaffFamily) return staff_name(g, r, v);

    const WeaponRecord* record = weapon ? g.weapons.find(v.type) : nullptr;
    const int kind = record ? record->weapon_kind : 0;
    int family = item.family < 0 ? family_by_kind(g, root, kind) : item.family;
    if (family == kTwoHandedSword && kind == 1) family = kSword;

    std::string name = std::string("Gen_") + quality_word(int((v.flags >> 16) & 0xF)) + element_word(v);
    if (has_word(family)) name += family == kCannonFamily ? "Kanone" : kWords[family];
    const bool jewel = item.category == cat::Ring || item.category == cat::Amulet;
    const uint32_t key = name_with_digit(g, r, name, bonus_digit(Balance(g.balance), v, jewel));
    return key ? key : key_of(g, std::string("EWT_") + kWords[has_word(item.family) ? item.family : 0]);
}

}  // namespace sacred::rules
