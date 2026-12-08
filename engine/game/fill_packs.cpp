#include "game/fill_packs.h"

#include <initializer_list>

#include "gamedata/gamedata.h"

namespace sacred::game {
namespace {

bool one_of(int32_t type, std::initializer_list<int32_t> list) {
    for (const int32_t t : list)
        if (t == type) return true;
    return false;
}

}  // namespace

int pack_slots(PackCounters& counters, int32_t type, int creature_class, const std::function<int32_t()>& rand,
               bool dungeon) {
    int slots = 0;
    const auto draw = [&rand, dungeon](int base, int spread) { return (base + rand() % spread) / (dungeon ? 2 : 1); };
    // Ein Zähler über 0 zählt herunter; wer ihn verbraucht findet, führt an und füllt ihn mit base + rand() % spread.
    auto counted = [&](int& counter, int base, int spread) {
        if (counter-- > 0) return;
        slots = draw(base, spread);
        counter = slots;
    };
    // Die Prüfungen laufen nacheinander wie im Original, nicht als Verzweigung.
    if (creature_class == 14 || one_of(type, {259, 260, 304, 305, 306, 307, 308, 313, 314}))
        counted(counters.bands, 3, 2);  // 0x47D755
    if (creature_class == 9 || one_of(type, {187, 205, 206, 207, 208, 253, 254, 255}))
        counted(counters.bands, 3, 2);                                       // 0x47D83C
    if (type == 326) slots = draw(4, 5);                                     // 0x47D917
    if (one_of(type, {319, 320, 321, 327})) counted(counters.tribes, 4, 5);  // 0x47D95B
    if (type == 567) slots = draw(3, 2);                                     // 0x47DA07
    if (one_of(type, {512, 568, 569, 570})) counted(counters.wolves, 2, 3);  // 0x47DA50
    if (one_of(type, {37, 43, 48, 67, 258})) slots = draw(3, 4);             // 0x47DAFC
    if (one_of(type, {76, 118})) counted(counters.tribes, 4, 2);             // 0x47DB94
    if (type == 146) slots = draw(4, 5);                                     // 0x47DC2F
    if (one_of(type, {140, 141})) counted(counters.tribes, 4, 5);            // 0x47DC73
    if (one_of(type, {212, 342, 343, 349})) slots = draw(3, 4);              // 0x47DD0F
    return slots;
}

int fill_density(int a, int b, int d, int hero_level, int lowest, int highest, const std::function<int32_t()>& rand) {
    const int lo = a * (100 + (a == b && d > 0 ? d / 2 : d)) / 100;
    const int hi = b * (100 + (a == b && d < 0 ? d / 2 : d)) / 100;
    if (hero_level <= lowest) return lo;
    if (hero_level >= highest) return hi;
    if (lo == hi) return lo;
    int from = lo < 0 ? 0 : lo, to = hi < 0 ? 1 : hi;
    if (from > to) {
        const int t = from;
        from = to;
        to = t;
    }
    return from == to ? from : from + rand() % (to - from + 1);
}

namespace {

constexpr int kWeapons = 5, kShields = 13;  // Kategorien aus Items.pak +0x2E

struct Draft {
    uint32_t first = 0, second = 0, worn = 0;
};

// Gemeinsamer Schluss beider Wege (0x480547..0x48086E).
std::vector<int32_t> finish(int32_t type, Draft d, const ItemMaker& m) {
    // Armbrust oder Muskete ohne die Bewegung dafür: ein Bogen, sonst eine einhändige Waffe (0x480547).
    if (d.first) {
        const int kind = m.weapon_kind(d.first);
        if ((kind == 12 || kind == 14) && !m.motion(0x8B)) d.first = m.pick(kWeapons, m.motion(0x72) ? 7 : 1);
    }
    // Eigene Listen einzelner Typen, nur mit einer Waffe (0x4805CF..0x4807A8).
    if (d.first) {
        if (type == 39 || type == 40) {
            d.first = 1800 + uint32_t(m.rand() % 5);  // Oger
        } else if (type == 49 || type == 51) {
            d.first = (m.rand() & 1) ? 1801 : 1802;  // Trolle
        } else if (type == 202 || type == 344 || type == 359) {
            if (type == 202) m.rand();  // sein erster Wurf wird überschrieben (0x480683)
            static const uint32_t kFetzer[3] = {1800, 1803, 1804};
            d.first = kFetzer[m.rand() % 3];
        } else if (type == 187 || one_of(type, {204, 205, 206, 207, 208, 253, 254, 255, 330, 331, 332})) {
            static const uint32_t kGuard[5] = {3651, 3652, 3655, 3656, 3657};  // Wachen der Fürsten
            if (!one_of(int32_t(d.first), {3651, 3652, 3655, 3656, 3657})) d.first = kGuard[m.rand() % 5];
            if (d.second && d.second != 3653 && d.second != 3654) d.second = 3653 + uint32_t(m.rand() & 1);
        } else if (!one_of(type, {76, 118, 127, 128, 129}) && d.first >= 1800 && d.first <= 1804) {
            static const uint32_t kPlain[5] = {1723, 1720, 1759, 1729, 1752};  // Ogerwaffen für alle anderen
            d.first = kPlain[d.first - 1800];
        }
    }
    std::vector<int32_t> out;
    if (d.first) {
        out.push_back(int32_t(d.first));
        // Den zweiten gibt es nur nach einer Waffe, die nicht von den Arten 2, 3, 4, 7, 12 ist (0x4807D6).
        const int kind = m.weapon_kind(d.first);
        if (d.second && kind >= 0 && kind != 2 && kind != 3 && kind != 4 && kind != 7 && kind != 12)
            out.push_back(int32_t(d.second));
    }
    if (d.worn)
        if (const uint32_t piece = m.worn(d.worn)) out.push_back(int32_t(piece));
    return out;
}

// Getragene Stücke je Typ (0x48013C..0x480547): rand() % 21, darüber hinaus nichts.
uint32_t worn_of(int32_t type, const ItemMaker& m) {
    struct Run {
        uint32_t first;
        int count;
    };
    Run a{0, 0}, b{0, 0};
    if (type == 38)
        a = {3785, 8};
    else if (type == 39 || type == 40)
        a = {3776, 9};
    else if (one_of(type, {76, 118, 127, 128, 129}))
        a = {3089, 6};
    else if (one_of(type, {4, 319, 320, 321}))
        a = {3754, 8}, b = {3160, 5};
    else if (one_of(type, {259, 304, 305, 306}))
        a = {3810, 16};
    else if (one_of(type, {260, 307, 308}))
        a = {3826, 11};
    else
        return 0;
    const int r = m.rand() % 21;
    if (r < a.count) return a.first + uint32_t(r);
    return r - a.count < b.count ? b.first + uint32_t(r - a.count) : 0;
}

// Waffenart nach den Angriffsbewegungen des Modells, 0 keine (0x47FD72..0x47FF96). Gewürfelt wird nur, wo die
// Bewegung da ist; die erste Wahl, die trifft, gilt.
int general_kind(int32_t type, const ItemMaker& m) {
    const bool one = m.motion(0x54), two = m.motion(0x59), bow = m.motion(0x72);
    if (m.motion(0x8B) && m.rand() % 7 == 2) return 12;
    // Elfen nach dem Namen ihres Typs ("ELVE", 0x47FE56): jeder zweite sofort mit Bogen.
    if (bow && one_of(type, {4, 5, 105, 108, 133, 134, 319, 320, 321, 326, 327, 693}) && (m.rand() & 1)) return 7;
    if (bow && m.rand() % 7 == 2) return 7;
    if (one && m.rand() % 5 == 2) return 1;
    if (two) {
        if (m.rand() % 5 == 2) return 2;
        if (m.rand() % 3 == 2 && one) return 1;
    }
    if (m.motion(0x77) && (m.rand() & 1)) return 8;
    if (m.motion(0x5E) && (m.rand() & 1)) return 3;
    if (m.motion(0x68)) {
        if (m.rand() & 1) return 5;
        if (m.motion(0x6D) && (m.rand() & 1)) return 5;
    }
    return 0;
}

}  // namespace

std::vector<int32_t> rule_items(int32_t type, const int32_t (&pool)[3], const int32_t (&chance)[3],
                                const std::vector<std::vector<uint32_t>>& pools, const ItemMaker& maker) {
    uint32_t made[3] = {0, 0, 0};
    for (int slot = 0; slot < 3; ++slot) {
        if (maker.rand() % 100 >= chance[slot] || pool[slot] < 0 || size_t(pool[slot]) >= pools.size()) continue;
        const std::vector<uint32_t>& items = pools[size_t(pool[slot])];
        if (!items.empty()) made[slot] = items.size() == 1 ? items[0] : items[size_t(maker.rand()) % items.size()];
    }
    return finish(type, Draft{made[0], made[1], made[2]}, maker);
}

std::vector<int32_t> general_items(int32_t type, bool below_hero, const ItemMaker& maker) {
    Draft d;
    const int kind = general_kind(type, maker);
    if (kind == 1) {
        d.first = maker.pick(kWeapons, 1);
        // Schild bei rand() & 3 == 1, sonst unter der Heldenstufe bei ungeradem Wurf (0x47FFDF..0x480037).
        if ((maker.rand() & 3) == 1 || (below_hero && (maker.rand() & 1))) d.second = maker.pick(kShields, -1);
    } else if (kind == 8) {
        d.first = d.second = maker.pick(kWeapons, 1);  // zwei Waffen desselben Typs
    } else if (kind) {
        d.first = maker.pick(kWeapons, kind);
    }
    d.worn = worn_of(type, maker);
    return finish(type, d, maker);
}

uint32_t armour_switch(const GameData& data, int32_t creature_type, uint32_t item) {
    // Abgeleitete Gegenstände zählen mit ihrem Stamm, bis zu sechs Eltern weit.
    uint32_t root = item;
    for (int i = 0; i < 6 && ((root >= 2000 && root <= 2999) || (root >= 6500 && root <= 7999)); ++i) {
        const WeaponRecord* w = data.weapons.find(root);
        root = w ? w->parent : 0;
    }
    // Verwandte Typen teilen die Stücke (0x43CA93..0x43CB63).
    int32_t t = creature_type;
    if (one_of(t, {118, 127, 128, 129, 142, 143}))
        t = 76;
    else if (t == 7)
        t = 6;
    else if (t == 40 || t == 77)
        t = 39;
    else if (one_of(t, {85, 86, 130}))
        t = 38;
    else if (one_of(t, {105, 108, 141}))
        t = 5;
    else if (one_of(t, {133, 140, 146, 319, 320, 321, 326, 327, 693}))
        t = 4;
    else if (one_of(t, {304, 305, 306}))
        t = 314;
    else if (one_of(t, {307, 308}))
        t = 313;
    else if (one_of(t, {322, 689, 690}))
        t = 315;
    else if (t == 699)
        t = 316;
    if (root >= data.items.size()) return item;
    const ItemType& it = data.items[root];
    if (root && (it.category() == 8 || it.category() == 20)) return item;  // Ringe und Amulette
    const uint16_t group = it.view().read<uint16_t>(0x74);                 // Liste in Rust.bin
    if (!group) return item;
    if (group >= data.rust.entries.size()) return 0;
    for (const auto& pair : data.rust.entries[group].pairs) {
        if (int32_t(pair.first) != t) continue;
        if (t < 32 || !pair.second) return item;  // Helden und ihre Vorlagen behalten das Stück
        return pair.second == 0x7E60 ? 0 : pair.second;
    }
    return 0;  // die Liste nennt den Typ nicht
}

}  // namespace sacred::game
