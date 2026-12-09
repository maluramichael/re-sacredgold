#include "rules/loot_filter.h"

#include <cctype>
#include <vector>

#include "gamedata/weapons.h"
#include "rules/item_rules.h"

namespace sacred::rules {
namespace {

struct ClassName {
    LootClass cls;
    const char* name;
};

constexpr ClassName kClassNames[] = {
    {LootClass::Weapon, "weapon"},     {LootClass::Shield, "shield"},   {LootClass::Armour, "armour"},
    {LootClass::Helmet, "helmet"},     {LootClass::Boots, "boots"},     {LootClass::Belt, "belt"},
    {LootClass::Shoulder, "shoulder"}, {LootClass::Arms, "arms"},       {LootClass::Greaves, "greaves"},
    {LootClass::Gloves, "gloves"},     {LootClass::Wings, "wings"},     {LootClass::Ring, "ring"},
    {LootClass::Amulet, "amulet"},     {LootClass::Potion, "potion"},   {LootClass::Book, "book"},
    {LootClass::Rune, "rune"},         {LootClass::Upgrade, "upgrade"}, {LootClass::Other, "other"},
};

std::string lower(const std::string& s) {
    std::string out;
    for (const char c : s) out += char(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool is_separator(char c) {
    return c == ',' || c == ';' || c == ' ' || c == '\t';
}

// Die Wörter einer Liste, getrennt durch Komma, Semikolon oder Leerzeichen.
std::vector<std::string> words_of(const std::string& text) {
    std::vector<std::string> out;
    std::string cur;
    for (const char c : text) {
        if (is_separator(c)) {
            if (!cur.empty()) out.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

// Nach dem Namen im Tooltip (hud::item_name_color): Qualität 15, 12 bis 14, 5 bis 11.
LootTier tier_of_quality(unsigned q) {
    if (q >= 15) return LootTier::Unique;
    if (q >= 12) return LootTier::Rare;
    if (q >= 5) return LootTier::Magic;
    return LootTier::Normal;
}

bool has_bonus(const ItemValues& v) {
    for (const uint32_t e : v.bonus_effect)
        if (e != 0) return true;
    return false;
}

}  // namespace

bool LootFilter::active() const {
    return state_.config.mode != LootMode::Off && !state_.original_mode && !state_.reveal;
}

LootShow LootFilter::decide(const LootItemInfo& item) const {
    if (!active() || item.gold || item.quest) return LootShow::Normal;
    if (item.tier == LootTier::Unique || item.tier == LootTier::Set) return LootShow::Normal;
    const LootFilterConfig& c = state_.config;
    const bool unwanted = item.tier < c.min_quality || (c.hide_types & loot_class_bit(item.cls)) != 0 ||
                          (c.min_value > 0 && item.worth < c.min_value);
    if (!unwanted) return LootShow::Normal;
    return c.mode == LootMode::Hide ? LootShow::Hidden : LootShow::Dim;
}

LootClass loot_class_of(int category) {
    switch (category) {
        case cat::Weapon:
            return LootClass::Weapon;
        case cat::Shield:
            return LootClass::Shield;
        case cat::Armour:
            return LootClass::Armour;
        case cat::Helmet:
            return LootClass::Helmet;
        case cat::Boots:
            return LootClass::Boots;
        case cat::Belt:
            return LootClass::Belt;
        case cat::Shoulder:
            return LootClass::Shoulder;
        case cat::Arms:
            return LootClass::Arms;
        case cat::Greaves:
            return LootClass::Greaves;
        case cat::Gloves:
            return LootClass::Gloves;
        case cat::Wings:
            return LootClass::Wings;
        case cat::Ring:
            return LootClass::Ring;
        case cat::Amulet:
            return LootClass::Amulet;
        case cat::Potion:
            return LootClass::Potion;
        case cat::Book:
            return LootClass::Book;
        case cat::Rune:
            return LootClass::Rune;
        case cat::Upgrade:
            return LootClass::Upgrade;
        default:
            return LootClass::Other;
    }
}

LootTier loot_tier_of(const ItemValues& v, bool set_piece) {
    if (set_piece) return LootTier::Set;
    const LootTier t = tier_of_quality((v.flags >> 16) & 0xFu);
    return t == LootTier::Normal && has_bonus(v) ? LootTier::Magic : t;
}

const char* loot_mode_name(LootMode m) {
    switch (m) {
        case LootMode::Off:
            return "off";
        case LootMode::Dim:
            return "dim";
        case LootMode::Hide:
            return "hide";
    }
    return "off";
}

const char* loot_tier_name(LootTier t) {
    switch (t) {
        case LootTier::Normal:
            return "normal";
        case LootTier::Magic:
            return "magic";
        case LootTier::Rare:
            return "rare";
        case LootTier::Unique:
            return "unique";
        case LootTier::Set:
            return "set";
    }
    return "normal";
}

const char* loot_class_name(LootClass c) {
    for (const ClassName& n : kClassNames)
        if (n.cls == c) return n.name;
    return "other";
}

bool parse_loot_mode(const std::string& text, LootMode* out) {
    const std::string t = lower(text);
    for (const LootMode m : {LootMode::Off, LootMode::Dim, LootMode::Hide})
        if (t == loot_mode_name(m)) {
            *out = m;
            return true;
        }
    return false;
}

bool parse_loot_tier(const std::string& text, LootTier* out) {
    const std::string t = lower(text);
    for (const LootTier v : {LootTier::Normal, LootTier::Magic, LootTier::Rare, LootTier::Unique, LootTier::Set})
        if (t == loot_tier_name(v)) {
            *out = v;
            return true;
        }
    return false;
}

bool parse_loot_classes(const std::string& text, uint32_t* mask) {
    uint32_t bits = 0;
    for (const std::string& w : words_of(lower(text))) {
        if (w == "none" || w == "gold") continue;
        const std::string name = w == "armor" ? "armour" : w;
        bool known = false;
        for (const ClassName& n : kClassNames)
            if (name == n.name) bits |= loot_class_bit(n.cls), known = true;
        if (!known) return false;
    }
    *mask = bits;
    return true;
}

std::string format_loot_classes(uint32_t mask) {
    std::string out;
    for (const ClassName& n : kClassNames)
        if (mask & loot_class_bit(n.cls)) out += (out.empty() ? "" : ",") + std::string(n.name);
    return out.empty() ? "none" : out;
}

}  // namespace sacred::rules
