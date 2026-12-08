#include "rules/smith.h"

#include <algorithm>

#include "rules/item_rules.h"

namespace sacred::rules {
namespace {

constexpr float kHundredth = 0.01f;  // 0x890CB0

// Die Werte, die ein gesockeltes Teil mitbringt (0x5BFB60): Schaden, Widerstände, A, D und +0x30.
template <class F>
void each_share(ItemValues& item, const ItemValues& part, const F& f) {
    for (int i = 0; i < kDamageKinds; ++i) {
        f(item.damage_max[i], part.damage_max[i]);
        f(item.damage_min[i], part.damage_min[i]);
        f(item.resist[i], part.resist[i]);
    }
    f(item.attack, part.attack);
    f(item.value_30, part.value_30);
    f(item.defense, part.defense);
}

void apply_shares(ItemValues& item, const ItemValues& part, int kind, int tier, bool add) {
    each_share(item, part, [&](auto& mine, auto theirs) {
        // Die Exe rechnet mit vorzeichenbehafteten 16 Bit (movsx, add/sub word).
        const int share = socket_share(int(int16_t(theirs)), kind, tier);
        int v = int16_t(int(int16_t(mine)) + (add ? share : -share));
        if (!add) v = std::max(0, v);
        mine = static_cast<std::remove_reference_t<decltype(mine)>>(v);
    });
}

}  // namespace

int socket_count(const ItemValues& v) {
    int n = 0;
    for (uint8_t s : v.sockets)
        if (s) ++n;
    return n;
}

bool smith_takes(int category, const ItemValues& v) {
    switch (category) {
        case cat::Weapon:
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
        case cat::Cannon:
            return socket_count(v) > 0;
        default:
            return false;
    }
}

bool socketable(uint32_t type, int category) {
    if (category == cat::Ring || category == cat::Amulet || category == cat::Upgrade || category == cat::Rune)
        return true;
    // Drachenkugeln 6075, 6076, Drachenschuppe 6089, heilige Zeichen 6112, 6113, Kopf eines Skelettkriegers 5100.
    return type == 6112 || type == 6113 || type == 6075 || type == 6076 || type == 6089 || type == 5100;
}

uint32_t upgrade_type(int button, int tier, bool dwarf) {
    const uint32_t t = uint32_t(std::clamp(tier, 0, kSmithTiers - 1));
    if (button == 0) return 8000 + t;
    if (button == 1) return 8020 + t;
    return (dwarf ? 8042u : 8030u) + t;
}

int smith_tier(Difficulty d, uint32_t creature_type) {
    return std::min(int(d) + (creature_type == 367 ? 1 : 0), kSmithTiers - 1);
}

int dwarf_tier(int skill) {
    return int(std::min(double(skill) * double(0.025f) + 0.5, 5.0));
}

float dwarf_price_factor(int skill) {
    return float(100.0 / (double(skill) + 79.0));
}

bool dwarf_allows(int item_level, int hero_level, int skill) {
    return item_level <= hero_level + skill / 4;
}

uint32_t smith_price(uint32_t worth, uint64_t waiting, int sockets, float factor) {
    // 5 P und 10 S als ganze Zahlen mal dem float 0,01, dann + 500, mal n und f: bei 53 Bit bleibt ein "glatter"
    // Preis knapp darunter (1000 mit einem Sockel kostet 549).
    const double sum =
        double(uint64_t(worth) * 5) * double(kHundredth) + double(waiting * 10) * double(kHundredth) + 500.0;
    return static_cast<uint32_t>(static_cast<int64_t>(sum * double(std::max(1, sockets)) * double(factor)));
}

int socket_share(int value, int kind, int tier) {
    const int k = kind == 1 ? 1 : (kind == 2 ? 3 : (kind == 3 || kind == 4 ? 9 : 0));
    const double f = double(k + tier) * double(kHundredth) + 1.0;
    return int(double(value) * f);
}

bool fill_socket(ItemValues& item, std::vector<ItemValues>& socketed, ItemValues part, int tier, int part_level) {
    if (int(socketed.size()) >= socket_count(item) || socketed.size() >= 8) return false;
    if (socketed.empty()) {
        // Vor dem ersten Teil: +0x14..+0x18, +0x1A, +0x1B nach +0x7A..+0x80 (0x5C0044).
        item.legacy[0] = item.required_level;
        for (int i = 0; i < 4; ++i) item.legacy[1 + i] = item.required[i];
        item.legacy[5] = item.skill;
        item.legacy[6] = item.skill_level;
    }
    if (part.skill_level > item.skill_level) {
        item.skill_level = part.skill_level;
        item.skill = part.skill;
    }
    part.smith_level = uint8_t(tier);
    const int kind = item.sockets[socketed.size()];
    socketed.push_back(part);
    apply_shares(item, part, kind, tier, true);
    // Danach rechnet 0x5D3AB0 den Gegenstand neu: Stufe mindestens die höchste der Teile, verlangte Stufe daraus,
    // verlangte Attribute 0 (0x5D490B), Marke Bit 31.
    item.level = uint8_t(std::clamp(std::max(int(item.level), part_level), 1, 255));
    item.required_level = uint8_t(required_level_for(item.level));
    for (uint8_t& r : item.required) r = 0;
    item.flags |= 0x80000000u;
    return true;
}

ItemValues empty_sockets(ItemValues& item, std::vector<ItemValues>& socketed, size_t index) {
    ItemValues back = socketed.at(index);
    back.smith_level = 0;
    for (size_t i = socketed.size(); i-- > 0;)
        apply_shares(item, socketed[i], i < 8 ? item.sockets[i] : 0, socketed[i].smith_level, false);
    item.required_level = item.legacy[0];
    for (int i = 0; i < 4; ++i) item.required[i] = item.legacy[1 + i];
    item.skill = item.legacy[5];
    item.skill_level = item.legacy[6];
    // Stufe aus der verlangten zurück: floor((r + 9) / 0,8 - 8,5) (0x5C051D).
    item.level = uint8_t(std::clamp(int(double(item.legacy[0] + 9) / double(0.8f) - 8.5), 0, 255));
    socketed.clear();
    return back;
}

ItemValues bonuses_only(const ItemValues& part) {
    ItemValues v = part;
    for (int i = 0; i < kDamageKinds; ++i) v.damage_min[i] = v.damage_max[i] = 0, v.resist[i] = 0;
    v.attack = v.defense = v.value_30 = 0;
    return v;
}

uint32_t trade_worth(const Balance& b, const ItemValues& v, int category, const std::vector<ItemValues>& socketed) {
    uint32_t w = item_worth(b, v, category);
    for (const ItemValues& part : socketed) w += part.price;
    return w;
}

}  // namespace sacred::rules
