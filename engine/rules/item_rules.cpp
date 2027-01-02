#include "rules/item_rules.h"

#include <algorithm>
#include <cmath>

#include "gamedata/bin_tables.h"
#include "gamedata/weapons.h"

namespace sacred::rules {

// ---- Größe -----------------------------------------------------------------------------------------------

ItemFootprint item_footprint(uint32_t type, int category, const WeaponRecord* w) {
    if (type == 4007) return {2, 2};
    if (w && w->width > 0 && w->height > 0) return {w->width, w->height};
    switch (category) {
        case cat::Weapon:
            if (type == 1715 || type == 1716 || type == 1717 || type == 1736 || type == 1763 || type == 1766)
                return {1, 4};
            return {1, 3};
        case cat::Armour:
        case cat::Shield:
            return {2, 3};
        case cat::Book:
            return {1, 2};
        case cat::Helmet:
        case cat::Boots:
        case cat::Shoulder:
        case cat::Arms:
        case cat::Greaves:
            return {2, 2};
        case cat::Belt:
        case cat::Gloves:
            return {2, 1};
        default:
            return {1, 1};
    }
}

bool is_armour(int category) {
    switch (category) {
        case cat::Armour:
        case cat::Shield:
        case cat::Helmet:
        case cat::Boots:
        case cat::Belt:
        case cat::Shoulder:
        case cat::Arms:
        case cat::Greaves:
        case cat::Gloves:
        case cat::Wings:
            return true;
        default:
            return false;
    }
}

// ---- Vorlagen --------------------------------------------------------------------------------------------

const WeaponModTemplate* find_template(const WpmodBin& wpmod, uint32_t type) {
    for (const WeaponModTemplate& t : wpmod.templates) {
        const uint32_t n = std::min<uint32_t>(5, t.words[5]);
        for (uint32_t i = 0; i < n; ++i)
            if (t.words[i] == type) return &t;
    }
    return nullptr;
}

const WeaponModTemplate* find_template_for_item(const WpmodBin& wpmod, const WeaponTable& weapons, uint32_t type) {
    uint32_t t = type;
    for (int hop = 0; hop < 6; ++hop) {
        const bool derived = (t >= 2000 && t <= 2999) || (t >= 6500 && t <= 7999);
        if (!derived) break;
        const WeaponRecord* w = weapons.find(t);
        if (!w || w->parent == 0) break;
        t = w->parent;
    }
    return find_template(wpmod, t);
}

// ---- Stufe ------------------------------------------------------------------------------------------------

int estimate_item_level(const ItemValues& v, int scale_percent) {
    float d = 0, d_max = 0;
    bool any_min = false;
    for (int k = 0; k < kDamageKinds; ++k) {
        d += (float(v.damage_min[k]) + float(v.damage_max[k])) / 2.0f;
        d_max += float(v.damage_max[k]);
        any_min = any_min || v.damage_min[k] != 0;
    }
    if (!any_min) d = d_max;
    float res = 0;
    for (int k = 0; k < kDamageKinds; ++k) res += float(v.resist[k]);
    float t = std::max(d + res, 1.0f);
    if (scale_percent > 0) t = 100.0f * t / float(scale_percent);
    const float x = std::max(t - 25.0f, 1.0f) * 100.0f / 250.0f;
    int level = static_cast<int>(std::floor(x + 0.5f));
    level = std::min(level, 255);
    return level == 0 ? 1 : level;
}

int required_level_for(int item_level) {
    return static_cast<int>(std::floor(std::max((float(item_level) + 9.0f) * 0.8f - 8.5f, 1.0f)));
}

// ---- Wert -------------------------------------------------------------------------------------------------

namespace {

float poly(float c0, float c1, float c2, float x) {
    return c2 * x * x + c1 * x + c0;
}

}  // namespace

float difficulty_divisor(Difficulty d) {
    static const float k[kDifficulties] = {1.0f, 1.0f / 1.33f, 1.0f / 1.66f, 0.5f, 1.0f / 2.33f};
    return k[int(d)];
}

uint32_t item_worth(const Balance& b, const ItemValues& v, int category, Difficulty dd) {
    if (category == cat::Potion) return v.price;
    if (category == cat::Book) return v.price ? v.price : 600;
    if (v.type >= 5132 && v.type <= 5135) return v.price;

    const uint32_t wd[kDamageKinds] = {bal::PriceDPh, bal::PriceDFe, bal::PriceDMa, bal::PriceDGi};
    const uint32_t wr[kDamageKinds] = {bal::PriceRPh, bal::PriceRFe, bal::PriceRMa, bal::PriceRGi};
    float d = 0, r = 0;
    for (int k = 0; k < kDamageKinds; ++k) {
        d += (float(v.damage_min[k]) + float(v.damage_max[k])) / 2.0f * b.f(wd[k]);
        r += float(v.resist[k]) * b.f(wr[k]);
    }
    float worth = 0;
    if (d > 0) worth = std::floor(poly(b.f(bal::PriceDmg, 0), b.f(bal::PriceDmg, 1), b.f(bal::PriceDmg, 2), d));
    if (r > 0) worth = std::floor(worth + poly(b.f(bal::PriceRes, 0), b.f(bal::PriceRes, 1), b.f(bal::PriceRes, 2), r));
    if (v.attack != 0) {
        const float x = float(v.attack);
        worth =
            std::floor(b.f(bal::PriceAwVw, 2) * x * x + b.f(bal::PriceAwVw, 1) * x + worth + b.f(bal::PriceAwVw, 0));
    }
    if (v.defense != 0) {
        const float x = float(v.defense);
        worth =
            std::floor(b.f(bal::PriceAwVw, 5) * x * x + b.f(bal::PriceAwVw, 4) * x + worth + b.f(bal::PriceAwVw, 3));
    }
    const bool jewel = category == cat::Ring || category == cat::Amulet;
    float factor = 1.0f;
    for (int s = 0; s < 8; ++s) {
        const uint32_t effect = v.bonus_effect[s] & 0xFFFF;
        if (effect == 0) continue;
        if (effect >= 840 && effect <= 867) continue;  // eigene Schlüssel, nicht nachgebaut
        const int attr = int((v.bonus_effect[s] >> 16) & 0xFF);
        const float value = float(v.bonus_value[s]);
        int boni = 4;
        if (effect < 200)
            boni = 0;
        else if (effect > 999)
            boni = 1;
        else if (effect >= 600 && effect <= 798)
            boni = 2;
        else if (effect >= 815 && effect <= 819)
            boni = 3;
        const float r3 = b.effect_record(effect, 3), r4 = b.effect_record(effect, 4), r5 = b.effect_record(effect, 5);
        if (attr == 0 && r3 == 0) {
            worth += std::max(0.0f, value * b.f(bal::PriceBoni, boni));
        } else if (r4 > 0) {
            const float f = (jewel ? r5 : 1.0f) * difficulty_divisor(dd);
            factor += std::floor(std::min(value * f / r4, r3)) / 10.0f;
        }
    }
    if (factor > 1.0f) worth = std::floor(worth * factor);
    const int q = int((v.flags >> 16) & 0xF);
    worth = std::floor(worth * (1.0f + float(q) / (jewel ? 2.0f : 8.0f)));
    for (uint8_t s : v.sockets)
        if (s >= 1 && s <= 3) worth = std::floor(worth * 1.1f);
    if (category == cat::Rune) worth = std::floor(worth / 50.0f);
    if (worth <= 0) return v.price;
    return static_cast<uint32_t>(worth * b.f(bal::PricePromille));
}

// ---- Handel -----------------------------------------------------------------------------------------------

namespace {
float trade_k(int trading_level) {
    const double t = trading_level > 0 ? 1.0 / double(trading_level) : 10.0;
    const double e = -std::log(0.9) / std::log(1.5);
    return static_cast<float>(1.0 - std::pow(1.0 + t, -e));
}
}  // namespace

uint32_t buy_price(uint32_t base, int trading_level) {
    return static_cast<uint32_t>((1.0f + trade_k(trading_level)) * float(base));
}

uint32_t sell_price(const Balance& b, uint32_t base, int trading_level, int charisma, int hero_level) {
    const float s = std::floor((1.0f - trade_k(trading_level)) * float(base));
    const float l = float(std::max(1, hero_level));
    const float m = b.f(bal::GoldX2Lev) * (10.0f * float(charisma) / (l + 9.0f)) * l * l / 15.0f +
                    b.f(bal::GoldXLev) / 20.0f * l * (float(std::max(0, trading_level)) + 20.0f);
    if (s + m <= 0) return 0;
    return static_cast<uint32_t>(s * m / (s + m));
}

// ---- Anforderungen ----------------------------------------------------------------------------------------

RequirementResult check_requirements(const ItemValues& v, const RequirementInput& in) {
    const uint32_t cls = v.flags & kAllHeroesMask;
    if (v.flags & 0x40) return RequirementResult::WrongClass;
    if (cls != 0 && cls != kAllHeroesMask && !(cls & hero_class_bit(in.hero_class)))
        return RequirementResult::WrongClass;
    if (v.required_level > in.level) return RequirementResult::Level;
    const int need[4] = {v.required[0], v.required[1], v.required[2], v.required[3]};
    const int have[4] = {in.attributes[kStrength], in.attributes[kDexterity], in.attributes[kCharisma],
                         in.attributes[kEndurance]};
    for (int i = 0; i < 4; ++i)
        if (need[i] > have[i]) return RequirementResult::Attribute;
    if (v.skill != 0) {
        int lvl = 0;
        for (const auto& s : in.skills)
            if (s.first == v.skill) lvl = s.second;
        if (lvl < v.skill_level || lvl == 0) return RequirementResult::Skill;
    }
    return RequirementResult::Ok;
}

// ---- Ausrüstung -------------------------------------------------------------------------------------------

bool class_has_slot(int hero_class, int slot) {
    if (slot == kLeftHand || slot == kRightHand || slot == kHorse) return true;
    if (slot == kHelmet || slot == kArmour || slot == kBelt || slot == kBoots || slot == kAmulet1 || slot == kRing1 ||
        slot == kRing2)
        return true;
    switch (hero_class) {
        case kSeraphim:
            return slot == kArms || slot == kShoulder || slot == kWings;
        case kGladiator:
            return slot == kGloves || slot == kArms || slot == kShoulder || slot == kGreaves;
        case kMage:
        case kWoodElf:
            return slot == kGloves || slot == kArms || slot == kAmulet2 || slot == kRing3 || slot == kRing4 ||
                   slot == kGreaves;
        case kDarkElf:
        case kVampiressDay:
        case kVampiressNight:
        case kDaemon:
            return slot == kGloves || slot == kArms || slot == kRing3 || slot == kRing4 || slot == kShoulder ||
                   slot == kGreaves;
        case kDwarf:
            return slot == kGloves || slot == kAmulet2 || slot == kRing3 || slot == kRing4 || slot == kCannon ||
                   slot == kShoulder;
        default:
            return false;
    }
}

bool slot_accepts(int slot, int category, uint32_t type, int weapon_kind) {
    switch (slot) {
        case kHelmet:
            return category == cat::Helmet;
        case kArmour:
            return category == cat::Armour;
        case kBelt:
            return category == cat::Belt;
        case kBoots:
            return category == cat::Boots;
        case kGloves:
            return category == cat::Gloves;
        case kArms:
            return category == cat::Arms;
        case kAmulet1:
        case kAmulet2:
            return category == cat::Amulet;
        case kRing1:
        case kRing2:
        case kRing3:
        case kRing4:
            return category == cat::Ring;
        case kCannon:
            return category == cat::Cannon;
        case kShoulder:
            return category == cat::Shoulder;
        case kGreaves:
            return category == cat::Greaves;
        case kWings:
            return category == cat::Wings;
        case kLeftHand:
            return category == cat::Shield || type == 5632 || type == 5633 ||
                   (category == cat::Weapon && (weapon_kind == 12 || weapon_kind == 14));
        case kRightHand:
            return category == cat::Weapon && weapon_kind != 12 && weapon_kind != 14 && type != 5632 && type != 5633;
        default:
            return false;
    }
}

int first_free_slot(int hero_class, const std::array<uint32_t, kEquipSlots>& worn, int category, uint32_t type,
                    int weapon_kind) {
    for (int s = 0; s < kEquipSlots; ++s)
        if (worn[size_t(s)] == 0 && class_has_slot(hero_class, s) && slot_accepts(s, category, type, weapon_kind))
            return s;
    return -1;
}

int weapon_hands(int weapon_kind, uint32_t type) {
    if (type >= 4067 && type <= 4072) return 2;
    switch (weapon_kind) {
        case 3:
        case 7:
        case 12:
            return 1;
        case 0:
        case 1:
        case 5:
        case 6:
        case 10:
            return 3;
        default:
            return 2;
    }
}

bool two_handed(int weapon_kind, uint32_t type) {
    if (type >= 4067 && type <= 4072) return true;
    return weapon_kind == 2 || weapon_kind == 3 || weapon_kind == 4 || weapon_kind == 7 || weapon_kind == 12;
}

bool class_may_wield(int hero_class, int weapon_kind, uint32_t type) {
    if (type >= 1800 && type <= 1804) return false;
    if (hero_class == kDwarf && (weapon_kind == 4 || weapon_kind == 7 || weapon_kind == 12)) return false;
    if (hero_class == kDaemon && weapon_kind == 7) return false;
    if (weapon_kind == 3 && hero_class != kGladiator && hero_class != kDwarf) return false;
    return true;
}

// ---- Sockel -----------------------------------------------------------------------------------------------

int family_max_sockets(const Balance& b, int family) {
    for (const BalanceItemList& l : b.table().item_lists)
        if (int(l.key) == family && !l.rows.empty() && l.rows[0].a == -1) return l.rows[0].c;
    return 0;
}

std::vector<int> roll_sockets(const Balance& b, Random& r, int max_sockets, int category, Difficulty d, bool merchant) {
    std::vector<int> kinds;
    if (category == cat::Book) return kinds;
    const int p1 = b.i(bal::SlotFeasibility) + (merchant ? b.i(bal::SlotProbBonusMerchant) : 0);
    if (r.below(1000) >= p1) return kinds;
    if (category == cat::Ring || category == cat::Amulet || max_sockets <= 0) return kinds;
    int n = 1;
    while (n < max_sockets && r.below(1000) < b.i(bal::SlotFeasibility2)) ++n;
    const int t = d == Difficulty::Bronze ? 0 : d == Difficulty::Silver ? 1 : 2;
    for (int i = 0; i < n; ++i) kinds.push_back(std::clamp(t + r.below(251) / 100, 1, 3));
    return kinds;
}

// ---- Gold -------------------------------------------------------------------------------------------------

int gold_amount(const Balance& b, Random& r, int creature_level) {
    const int a = b.i(bal::GoldProLevelA), bb = b.i(bal::GoldProLevelB);
    const int g = a + ((std::max(1, creature_level) - 1) * (bb - a)) / 100;
    return std::max(1, g - g / 6 + r.below(g / 3 + 1));
}

uint32_t gold_pile_type(Random& r, int level) {
    // 0x55A764..0x55A7D0: jeder Wurf fällt vor der Stufenprüfung.
    if (r.below(13) != 0 || level < 5) return 5132;
    if (r.below(7) != 0 || level < 10) return 5133;
    if (r.below(4) != 0 || level < 20) return 5134;
    return 5135;
}

// ---- Tränke -----------------------------------------------------------------------------------------------

int healing_percent(const Balance& b, PotionSize s, Difficulty d) {
    const int div = std::max(1, b.i(bal::PotionDiv, int(d)));
    return std::min(100, b.i(bal::HealingPotion, int(s)) / div);
}

int healing_potion_size(uint32_t type) {
    switch (type) {
        case 5056:
        case 5171:
            return int(PotionSize::Small);
        case 5057:
        case 5145:
            return int(PotionSize::Medium);
        case 5058:
        case 5140:
        case 3999:
            return int(PotionSize::Large);
        default:
            return -1;
    }
}

bool is_combo_potion(uint32_t type) {
    return type == 5141 || type == 5146 || type == 5172;
}

int belt_kind(uint32_t type) {
    switch (type) {
        case 3999:
        case 5056:
        case 5057:
        case 5058:
        case 5140:
        case 5145:
        case 5171:
            return 1;
        case 5137:
        case 5142:
        case 5168:
            return 2;
        case 5059:
        case 5060:
        case 5061:
        case 5138:
        case 5143:
        case 5169:
            return 3;
        case 5139:
        case 5144:
        case 5170:
            return 4;
        case 5062:
        case 5063:
        case 5064:
        case 5141:
        case 5146:
        case 5172:
            return 5;
        default:
            return 0;
    }
}

int drink_healing(const Balance& b, PotionSize s, Difficulty d, int health, int max_h, bool* used) {
    if (used) *used = false;
    if (health >= max_h) return health;
    if (used) *used = true;
    const int gain = max_h * healing_percent(b, s, d) / 100;
    return std::min(max_h, health + gain);
}

}  // namespace sacred::rules
