#include "rules/runes.h"

#include <algorithm>
#include <iterator>

#include "rules/arts.h"
#include "rules/types.h"

namespace sacred::rules {

namespace {

bool vampiress(int hero_class) {
    return hero_class == kVampiressDay || hero_class == kVampiressNight;
}

HeroArt* entry(std::vector<HeroArt>& arts, int id) {
    for (HeroArt& a : arts)
        if (a.id == id) return &a;
    return nullptr;
}

void add_entry(std::vector<HeroArt>& arts, uint32_t kind, int id) {
    if (entry(arts, id)) return;
    HeroArt a;
    a.kind = kind;
    a.id = uint16_t(id);
    a.flags = 1;  // Bit 0: von einer Rune
    a.factor = 1.0f;
    arts.push_back(a);
}

// Rundum, Hardhit, Attacke, Kick: die Kunst jeder Klasse (0x581D40).
const int kGeneric[4][9] = {{1000, 1078, 1090, 1057, 1069, 1065, 1061, 1073, 1038},
                            {1001, 1079, 1091, 1058, 1062, 1066, 1070, 1074, 1039},
                            {1002, 1080, 1092, 1059, 1063, 1067, 1071, 1075, 1040},
                            {1009, 1093, 1060, 1064, 1068, 1072, 1076, 1041, 0}};

// Eintrag, dem ein Bonus der Kunst id gilt.
HeroArt* bonus_target(std::vector<HeroArt>& arts, int id) {
    for (const auto& group : kGeneric) {
        if (std::find(std::begin(group), std::end(group), id) == std::end(group)) continue;
        for (int member : group)
            if (member)
                if (HeroArt* a = entry(arts, member)) return a;
        return nullptr;
    }
    return entry(arts, id);
}

void add_bonus(std::vector<HeroArt>& arts, HeroArt& a, int hero_class, int v) {
    const auto raise = [v](HeroArt& x) {
        const int n = int(x.temp_level) + v;
        if (v > 0 && n <= 255) x.temp_level = uint8_t(n);
    };
    raise(a);
    // 0x581F80: den Partner mit, wo die Liste ihn hält.
    if (HeroArt* p = entry(arts, partner_art(a.id, hero_class)))
        if (a.id != 1023) raise(*p);
}

}  // namespace

uint32_t art_kind_for(int art_id, int hero_class) {
    const uint32_t bit = hero_class_bit(hero_class);
    if (const WeaponArtRecord* w = known_weapon_art(art_id))
        if (w->classes & bit) return 2;
    if (const SpellRecord* s = known_spell(art_id))
        if (s->classes & bit) return 1;
    return 0;
}

int partner_art(int art_id, int hero_class) {
    if (vampiress(hero_class)) {
        static const int pairs[8][2] = {{1022, 1023}, {1024, 1025}, {1026, 1027}, {1028, 1029},
                                        {1073, 1038}, {1074, 1039}, {1075, 1040}, {1076, 1041}};
        for (const auto& p : pairs) {
            if (art_id == p[0]) return p[1];
            if (art_id == p[1]) return p[0];
        }
    }
    if (hero_class == kDaemon) {
        static const int pairs[5][2] = {{1094, 1091}, {1097, 1092}, {1099, 1101}, {1098, 1102}, {1100, 1103}};
        for (const auto& p : pairs) {
            if (art_id == p[0]) return p[1];
            if (art_id == p[1]) return p[0];
        }
    }
    return 0;
}

bool read_rune(std::vector<HeroArt>& arts, int art_id, int hero_class) {
    const uint32_t kind = art_id ? art_kind_for(art_id, hero_class) : 0;
    if (!kind) return false;
    const int partner = partner_art(art_id, hero_class);
    if (!entry(arts, art_id)) {
        add_entry(arts, kind, art_id);
        if (partner) add_entry(arts, kind, partner);
    }
    HeroArt* a = entry(arts, art_id);
    if (a->level >= 255) return false;
    ++a->level;
    a->flags |= 1;
    if (HeroArt* p = partner ? entry(arts, partner) : nullptr)
        if (art_id != 1023 && p->level < 255) {  // Eigenheit: 1023 hebt 1022 nicht mit
            ++p->level;
            p->flags |= 1;
        }
    return true;
}

void apply_art_bonuses(std::vector<HeroArt>& arts, int hero_class, const std::map<int, int>& items,
                       const std::map<int, int>& sets, const AllArtsBonus& all) {
    for (HeroArt& a : arts) a.temp_level = 0;
    for (const auto& b : items)
        if (HeroArt* a = bonus_target(arts, b.first)) add_bonus(arts, *a, hero_class, b.second);
    for (const auto& b : sets)
        if (HeroArt* a = entry(arts, b.first)) add_bonus(arts, *a, hero_class, b.second);
    for (HeroArt& a : arts) {
        const bool spell = a.kind == 1 || a.id == 1019;
        const int of_kind = !spell ? all.weapon_arts : hero_class == kDwarf ? 0 : all.spells;
        a.temp_level = uint8_t(std::clamp(int(a.temp_level) + all.every + of_kind, 0, 255));
    }
}

}  // namespace sacred::rules
