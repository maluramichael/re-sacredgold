#include "rules/loot.h"

#include <algorithm>
#include <cmath>

#include "gamedata/gamedata.h"
#include "rules/character.h"
#include "rules/combat.h"
#include "rules/item_rules.h"
#include "rules/item_sets.h"

namespace sacred::rules {

namespace {
constexpr int kCategories = 64;
const std::vector<LootCandidate> kNoCandidates;

// Runentypen der Beute (Tabelle der Exe bei 0x9565A0, Dateibyte 0x5565A0; Wahl rand() % 123).
const uint32_t kRunes[123] = {
    5375, 5376, 5377, 5378, 5379, 5381, 5385, 5387, 5391, 5392, 5393, 5394, 5395, 5396, 5397, 5398, 5399, 5400,
    5401, 5402, 5403, 5404, 5405, 5406, 5407, 5408, 5409, 5410, 5411, 5412, 5413, 5414, 5415, 5416, 5417, 5418,
    5553, 5554, 5555, 5556, 5557, 5558, 5559, 5560, 5561, 5562, 5563, 5565, 5566, 5567, 5568, 5569, 5570, 5571,
    5572, 5573, 5576, 5577, 5578, 5579, 5580, 5581, 5582, 5583, 5584, 5585, 5586, 5587, 5592, 5593, 5594, 5595,
    5596, 5597, 5598, 5600, 5602, 5604, 5606, 5609, 5611, 5612, 5613, 5614, 5615, 5616, 5617, 5618, 5619, 5621,
    5623, 5624, 5625, 5626, 5627, 5628, 5634, 5636, 5637, 5638, 5639, 5640, 5641, 5642, 5643, 5644, 5645, 5646,
    5767, 5768, 5769, 5770, 5771, 5772, 5773, 5774, 5775, 5777, 5778, 5779, 5780, 5781, 5782};

bool excluded_type(uint32_t t) {
    return (t >= 5120 && t <= 5131) || t == 5632 || t == 5633;
}
}  // namespace

// ---- Tabellen ---------------------------------------------------------------------------------------------

LootTables::LootTables(const GameData& g) : g_(&g), by_category_(kCategories), sets_(g.sets) {
    const SetIndex& sets = sets_;
    for (const WeaponRecord& w : g.weapons.records()) {
        // Einzigartige (0x5D4AC0, 0x55B598): jeder Typ mit Vorlage und Qualität 15.
        if ((w.values.flags & 0xF0000u) == 0xF0000u && (w.id() < 7911 || w.id() > 7930) && w.id() < g.items.size() &&
            !sets.set_of(w.id()))
            if (const WeaponModTemplate* tm = find_template_for_item(g.wpmod, g.weapons, w.id()))
                uniques_.push_back({w.id(), int(tm->words[38]), record_values(g, w.id()).required_level});
        const uint32_t type = w.id();
        if (type == 0 || type >= 8191 || type >= g.items.size() || excluded_type(type)) continue;
        const ItemType& it = g.items[type];
        if (!it.used) continue;
        const int category = it.category();
        if (category <= 0 || category >= kCategories) continue;
        const WeaponModTemplate* tm = find_template_for_item(g.wpmod, g.weapons, type);
        if (!tm || int32_t(tm->words[38]) == -1) continue;
        LootCandidate c;
        c.type = type;
        c.min_level = int(tm->words[39]);
        c.drop_quality = int(tm->words[40]);
        c.required_level = w.values.required_level;
        c.record_level = w.values.level;
        c.class_bits = w.values.flags & kAllHeroesMask;
        c.left_out = sets.set_of(type) != 0 || (w.values.flags & 0x100000u) != 0 ||
                     ((w.values.flags & 0xF0000u) == 0xF0000u && tm->words[38] == 29);
        by_category_[size_t(category)].push_back(c);
    }
}

Balance LootTables::balance() const {
    return Balance(g_->balance);
}

const std::vector<LootCandidate>& LootTables::candidates(int category) const {
    if (category < 0 || category >= int(by_category_.size())) return kNoCandidates;
    return by_category_[size_t(category)];
}

size_t LootTables::candidate_count() const {
    size_t n = 0;
    for (const auto& v : by_category_) n += v.size();
    return n;
}

// ---- Einzigartige und Setteile ----------------------------------------------------------------------------

ItemValues record_values(const GameData& g, uint32_t type) {
    ItemValues v{};
    const WeaponRecord* w = g.weapons.find(type);
    if (w) v = w->values;
    v.type = type;
    const int category = type < g.items.size() ? g.items[type].category() : 0;
    if (!w || category == cat::Potion || category == cat::Book || (type >= 5132 && type <= 5135)) return v;
    if (category == cat::Rune) {
        v.level = 1;
        v.required_level = 1;
        return v;
    }
    const WeaponModTemplate* tm = find_template_for_item(g.wpmod, g.weapons, type);
    const int level = estimate_item_level(v, tm ? int(tm->words[6]) : 0);
    v.level = uint8_t(level);
    v.required_level = uint8_t(required_level_for(level));
    for (auto& a : v.required) a = 0;
    return v;
}

ItemValues raised_item(const LootTables& t, uint32_t type, int lo, Difficulty d) {
    const GameData& g = t.data();
    ItemValues v = record_values(g, type);
    const int category = type < g.items.size() ? g.items[type].category() : 0;
    const WeaponModTemplate* tm = find_template_for_item(g.wpmod, g.weapons, type);
    if (!tm || category == cat::Rune) return v;
    const Balance b = t.balance();
    const int old_level = v.level;
    const int step = old_level / 2 >= 15 ? old_level / 2 : 15;
    // NOLINTNEXTLINE(bugprone-incorrect-roundings): wie die Exe: 0,5 addieren und abschneiden
    const int steps = static_cast<int>(float(std::max(lo, old_level) - old_level) / float(step) + 0.5f);
    const int level = old_level + steps * step;

    v.flags |= 0x20000000u;
    // Ein Verhältnis für alles: das Budget S f 0,01 zur eigenen Summe (Mittel der Schäden plus Widerstände).
    const auto damage_sum = [&v] {
        float s = 0;
        for (int k = 0; k < kDamageKinds; ++k) s += float(int16_t(v.damage_min[k])) + float(int16_t(v.damage_max[k]));
        return s * 0.5f;
    };
    const auto resist_sum = [&v] {
        float s = 0;
        for (int k = 0; k < kDamageKinds; ++k) s += float(v.resist[k]);
        return s;
    };
    const float own = damage_sum() + resist_sum();
    const float f =
        b.f(bal::SpawnWeaponMin) + (b.f(bal::SpawnWeaponMax) - b.f(bal::SpawnWeaponMin)) * float(level) * 0.01f;
    const float budget = float(tm->words[6]) * f * 0.01f;
    const float ratio = own > 1.1920929e-7f ? budget / own : 1.0f;
    // NOLINTNEXTLINE(bugprone-incorrect-roundings): wie die Exe: 0,5 addieren und abschneiden
    const auto grow = [ratio](int x) { return static_cast<int>(float(x) * ratio + 0.5f); };
    for (int k = 0; k < kDamageKinds; ++k) {
        v.damage_min[k] = uint16_t(grow(v.damage_min[k]));
        v.damage_max[k] = uint16_t(grow(v.damage_max[k]));
        v.resist[k] = int16_t(grow(v.resist[k]));
    }
    v.attack = int16_t(grow(v.attack));
    v.defense = int16_t(grow(v.defense));
    // Fehlt am Budget etwas, bekommt es der erste Höchstschaden, sonst der erste Widerstand.
    const float damage = damage_sum(), sum = damage + resist_sum();
    if (sum + 0.5f < budget) {
        // NOLINTNEXTLINE(bugprone-incorrect-roundings): wie die Exe: 0,5 addieren und abschneiden
        const int rest = static_cast<int>(budget - sum + 0.5f);
        for (int k = 0; k < kDamageKinds; ++k) {
            if (damage != 0 && v.damage_max[k]) {
                v.damage_max[k] = uint16_t(v.damage_max[k] + rest);
                break;
            }
            if (damage == 0 && v.resist[k]) {
                v.resist[k] = int16_t(v.resist[k] + rest);
                break;
            }
        }
    }
    const int new_level = std::max(1, estimate_item_level(v, int(tm->words[6])));
    v.level = uint8_t(new_level);
    v.required_level = uint8_t(required_level_for(new_level));
    v.flags |= uint32_t(int(d) + 1) << 24;
    static const float factor[kDifficulties] = {1.0f, 1.33f, 1.66f, 2.0f, 2.33f};
    const float df = factor[int(d)];
    for (int s = 0; s < 8; ++s) {
        const uint32_t effect = v.bonus_effect[s] & 0xFFFF;
        const int value = int(v.bonus_value[s]);
        const float per_level = effect ? b.effect_record(effect, 2) : 0.0f;
        if (!effect || (v.bonus_effect[s] & 0xFF0000u) || per_level < 1e-5f) {
            // NOLINTNEXTLINE(bugprone-incorrect-roundings): wie die Exe: 0,5 addieren und abschneiden
            v.bonus_value[s] = int16_t(static_cast<int>(float(value) * df + 0.5f));
            continue;
        }
        const float per_step = b.effect_record(effect, 4);
        // NOLINTNEXTLINE(bugprone-incorrect-roundings): wie die Exe: 0,5 addieren und abschneiden
        const int k = per_step > 0 ? static_cast<int>(float(value) / (float(old_level + 9) * per_step) + 0.5f) : 0;
        const float x = std::min(float(new_level + 9) * per_level, float(new_level + 9) * float(k) * per_step) * df;
        const int grown = static_cast<int>(std::max(x, 1.0f));
        if (uint32_t(grown) > uint32_t(value))  // ein negativer Wert ändert sich nie
            v.bonus_value[s] = int16_t(grown);
    }
    v.price = item_worth(b, v, category, d);
    return v;
}

uint32_t roll_set_piece(const LootTables& t, Random& r, int hero_class, int hero_level,
                        const std::vector<uint32_t>& worn) {
    const GameData& g = t.data();
    const SetIndex& sets = t.sets();
    const auto has_template = [&g](uint32_t type) {
        const WeaponModTemplate* tm = find_template_for_item(g.wpmod, g.weapons, type);
        return tm && int32_t(tm->words[38]) != -1;
    };
    const bool by_class = r.below(100) < 60;
    const uint32_t bit = hero_class >= 1 && hero_class <= 9 ? hero_class_bit(hero_class) : kAllHeroesMask;
    std::vector<int> open;
    for (int s : sets.sets()) {
        const std::vector<uint32_t>& pieces = sets.pieces(s);
        if (pieces.empty()) continue;
        if (by_class) {
            const uint32_t first = pieces.front();
            const WeaponRecord* w = g.weapons.find(first);
            if (!w || !(w->values.flags & bit) || (first >= 5101 && first <= 5106) || !has_template(first) ||
                record_values(g, first).required_level > hero_level)
                continue;
        } else if (std::none_of(pieces.begin(), pieces.end(), has_template)) {
            continue;
        }
        open.push_back(s);
    }
    if (open.empty()) return 0;
    const int set = open.size() == 1 ? open[0] : open[size_t(r.below(int(open.size())))];
    std::vector<uint32_t> ok;
    for (uint32_t type : sets.pieces(set)) {
        if (!has_template(type)) continue;
        if (std::find(worn.begin(), worn.end(), type) != worn.end() && r.below(100) >= 50) continue;
        ok.push_back(type);
    }
    if (ok.empty()) return 0;
    const uint32_t type = ok.size() == 1 ? ok[0] : ok[size_t(r.below(int(ok.size())))];
    const int level = record_values(g, type).level;
    return hero_level > 4 * level / 5 ? type : 0;
}

uint32_t roll_unique(const LootTables& t, Random& r, uint32_t chosen_type, int hero_level) {
    const GameData& g = t.data();
    const WeaponModTemplate* tm = find_template_for_item(g.wpmod, g.weapons, chosen_type);
    if (!tm) return 0;
    std::vector<uint32_t> ok;
    for (const UniqueCandidate& u : t.uniques())
        if (u.family == int(tm->words[38]) && u.required_level <= hero_level) ok.push_back(u.type);
    if (ok.empty() || r.below(100) >= 30) return 0;
    return ok.size() == 1 ? ok[0] : ok[size_t(r.below(int(ok.size())))];
}

// ---- Schaden aus der Vorlage ------------------------------------------------------------------------------

DamageSplit roll_template_damage(Random& r, const WeaponModTemplate& t, float f, Difficulty dd) {
    DamageSplit out;
    static const float dterm[kDifficulties] = {0.0f, 0.34f, 0.67f, 1.0f, 1.34f};
    const float d = dterm[int(dd)];
    // Wörter 8..19: (Chance, min, max) für physisch, Feuer, Magie, Gift.
    auto chance = [&](int k) { return int(t.words[8 + 3 * k]); };
    auto rr = [&](int k) { return float(r.roll(int(t.words[9 + 3 * k]), int(t.words[10 + 3 * k]))); };
    bool any_chance = false;
    for (int k = 0; k < kDamageKinds; ++k) any_chance = any_chance || chance(k) > 0;
    if (!any_chance) return out;
    const float s = float(t.words[6]);
    const float p = std::max(s * f / 100.0f + 0.5f, 1.0f);
    float a[kDamageKinds] = {};
    bool taken[kDamageKinds] = {};
    float elem_sum = 0;
    // Feuer, Magie, Gift, zuletzt physisch; jede Art würfelt ihre Chance.
    if (r.below(100) < chance(kFire)) {
        taken[kFire] = true;
        a[kFire] = std::floor(std::max(rr(kFire) * p / 100.0f, 1.0f));
        elem_sum += std::floor(a[kFire] * d);
    }
    if (r.below(100) < chance(kMagic)) {
        taken[kMagic] = true;
        a[kMagic] = std::floor(std::max((1.0f + d) * rr(kMagic) * p / 100.0f, 1.0f));
        elem_sum += std::floor(a[kMagic] * d);
    }
    if (!(taken[kFire] && taken[kMagic]) && r.below(100) < chance(kPoison)) {
        taken[kPoison] = true;
        a[kPoison] = std::floor(std::max((1.0f + d) * rr(kPoison) * p / 100.0f, 1.0f));
        elem_sum += std::floor(a[kPoison] * d);
    }
    const bool any_elem = taken[kFire] || taken[kMagic] || taken[kPoison];
    if (r.below(100) < chance(kPhysical)) {
        taken[kPhysical] = true;
        a[kPhysical] = any_elem ? std::floor(std::max(rr(kPhysical) * p / 100.0f - elem_sum, 0.0f)) : std::floor(p);
    }
    const float q = float(t.words[7]) / 100.0f;
    if (taken[kPhysical] && !any_elem) {
        const float m = std::floor(p + 0.5f);
        out.min[kPhysical] = uint16_t(std::floor(std::max(m * (1.0f - q), 1.0f)));
        out.max[kPhysical] = uint16_t(std::floor(m * (1.0f + q)));
        return out;
    }
    float total = 0;
    for (float v : a) total += v;
    if (total <= 0) return out;
    float n[kDamageKinds] = {}, sum_n = 0;
    for (int k = 0; k < kDamageKinds; ++k) {
        n[k] = std::floor(a[k] * p / total);
        sum_n += n[k];
    }
    const float rest = std::floor(p - sum_n + 0.5f);
    for (int k = 0; k < kDamageKinds; ++k)
        if (a[k] > 0) {
            n[k] += rest;
            break;
        }
    for (int k = 0; k < kDamageKinds; ++k) {
        if (n[k] <= 0) continue;
        out.min[k] = uint16_t(std::floor(std::max(n[k] - n[k] * q, 1.0f)));
        out.max[k] = uint16_t(std::floor((1.0f + q) * n[k]));
    }
    return out;
}

namespace {

// Widerstände (0x5D0600): gleiches Budget, Chancen in den Wörtern 20..31, ohne Schwierigkeit und ohne Spanne.
void roll_template_resist(Random& r, const WeaponModTemplate& t, float f, int16_t out[kDamageKinds]) {
    float a[kDamageKinds] = {};
    bool any = false;
    for (int k = 0; k < kDamageKinds; ++k) {
        const int ch = int(t.words[20 + 3 * k]);
        if (ch <= 0) continue;
        any = true;
        if (r.below(100) < ch) a[k] = float(r.roll(int(t.words[21 + 3 * k]), int(t.words[22 + 3 * k])));
    }
    if (!any) return;
    const float p = std::max(float(t.words[6]) * f / 100.0f + 0.5f, 1.0f);
    float total = 0;
    for (float v : a) total += v;
    if (total <= 0) return;
    float sum_n = 0, n[kDamageKinds] = {};
    for (int k = 0; k < kDamageKinds; ++k) {
        n[k] = std::floor(a[k] * p / total);
        sum_n += n[k];
    }
    const float rest = std::floor(p - sum_n + 0.5f);
    for (int k = 0; k < kDamageKinds; ++k)
        if (a[k] > 0) {
            n[k] += rest;
            break;
        }
    for (int k = 0; k < kDamageKinds; ++k) out[k] = int16_t(n[k]);
}

// Ein magischer Bonus (0x5D4CE0) in den ersten freien Platz.
void roll_magic_bonus(const Balance& b, Random& r, const WeaponModTemplate& t, int level, Difficulty d, ItemValues& v) {
    for (const WeaponModBonus& e : t.bonuses) {
        const int chance = int(e.v[0] & 0xFFFF);
        const int roll = r.roll(0, 99);
        if (!(chance > roll)) continue;
        const uint16_t condition = uint16_t(e.v[0] >> 16);
        uint32_t effect = e.v[1];
        const uint32_t list = e.v[3];
        // Listenboni ziehen aus 34 Listen der Exe (0x5E2310), nicht in den Daten: hier ohne Wirkung (offen).
        if (list != 0) effect = 0;
        const int16_t lo = int16_t(e.v[2] & 0xFFFF), hi = int16_t(e.v[2] >> 16);
        const int d1 = e.v[4] ? int(e.v[4]) : 20, d2 = e.v[5] ? int(e.v[5]) : 10;
        const uint32_t id = effect & 0xFFFF;
        const bool attr = (effect >> 16) != 0;
        const float fac = difficulty_factor(d);
        float value = float(r.roll(lo, hi)) * fac;
        if (attr)
            value = std::min(value, b.effect_record(id, 0) * fac);
        else if (b.effect_record(id, 2) < 1.1920929e-7f)
            value = std::min(value, b.effect_record(id, 3) * fac);
        else
            value = float(level + 9) * fac * value * 0.01f;
        int iv = static_cast<int>(std::max(1.0f, value));
        if (id >= 600 && id <= 798)
            iv = std::max(1, (level + 9) / d2);
        else if (id != 0 && id <= 200)
            iv = std::max(1, (level + 9) / d1);
        for (int s = 0; s < 8; ++s)
            if (v.bonus_condition[s] == 0 && v.bonus_effect[s] == 0) {
                v.bonus_condition[s] = condition;
                v.bonus_effect[s] = effect;
                v.bonus_value[s] = int16_t(iv);
                break;
            }
        return;
    }
}

}  // namespace

// ---- Item-Erzeugung ---------------------------------------------------------------------------------------

MadeItem make_item(const LootTables& tables, Random& r, uint32_t type, int level, Difficulty d, bool merchant) {
    const GameData& g = tables.data();
    const Balance b = tables.balance();
    MadeItem out;
    const WeaponRecord* rec = g.weapons.find(type);
    if (rec) out.values = rec->values;
    out.values.type = type;
    const float min_factor = b.f(bal::MinLevelFactor);
    level = std::min(level, static_cast<int>(216.0f / min_factor));
    const WeaponModTemplate* tm = find_template_for_item(g.wpmod, g.weapons, type);
    const int category = type < g.items.size() ? g.items[type].category() : 0;
    if (!tm || category == 0x10 || category == 0x1C || tm->words[38] == 29) {
        out.make_level = level;
        return out;
    }
    ItemValues v{};
    v.type = type;
    if (rec && category != cat::Weapon && category != cat::Shield && category != cat::Ring)
        v.flags = rec->values.flags & kAllHeroesMask;
    v.flags |= (tm->words[38] & 0xFF) << 8;
    const float f =
        b.f(bal::SpawnWeaponMin) + (b.f(bal::SpawnWeaponMax) - b.f(bal::SpawnWeaponMin)) / 100.0f * float(level);
    int item_level = level;
    if (float(level) < float(tm->words[39]) * min_factor)
        item_level = static_cast<int>(float(tm->words[39]) / min_factor);
    v.level = uint8_t(std::min(item_level, 255));

    const DamageSplit dmg = roll_template_damage(r, *tm, f, d);
    for (int k = 0; k < kDamageKinds; ++k) {
        v.damage_min[k] = dmg.min[k];
        v.damage_max[k] = dmg.max[k];
    }
    roll_template_resist(r, *tm, f, v.resist);
    if (r.below(100) < int(tm->words[32]))
        v.attack =
            int16_t(std::floor(double(r.roll(int(tm->words[33]), int(tm->words[34]))) * double(f) * double(0.01f)));
    if (r.below(100) < int(tm->words[35]))
        v.defense =
            int16_t(std::floor(double(r.roll(int(tm->words[36]), int(tm->words[37]))) * double(f) * double(0.01f)));
    // Dreiergruppen: Klassenbit (10..17) oder Fertigkeit (> 100).
    static const uint32_t class_bit[8] = {0x2, 0x1, 0x10, 0x8, 0x4, 0x20, 0x400000, 0x800000};
    for (int i = 0; i < 3; ++i) {
        const int ch = int(tm->words[41 + 3 * i]);
        const uint32_t id = tm->words[50 + i];
        if (ch >= 101 || id == 0) continue;
        if (!(r.below(100) < ch)) continue;
        const int div = tm->words[42 + 3 * i] ? int(tm->words[42 + 3 * i]) : 5;
        const int value = item_level / div;
        if (id >= 10 && id <= 17)
            v.flags |= class_bit[id - 10];
        else if (id > 100) {
            v.skill = uint8_t(id - 100);
            v.skill_level = uint8_t(std::clamp(value, 0, 255));
        }
    }
    v.flags |= 0x10000000u | (uint32_t(0x11 + int(d)) << 24);
    roll_magic_bonus(b, r, *tm, item_level, d, v);
    const std::vector<int> sockets =
        roll_sockets(b, r, family_max_sockets(b, int(tm->words[38] & 0xFF)), category, d, merchant);
    for (size_t i = 0; i < sockets.size() && i < 8; ++i) v.sockets[i] = uint8_t(sockets[i]);
    // Stufe und verlangte Stufe aus den Werten (0x5D3AB0), Preis.
    const int est = estimate_item_level(v, int(tm->words[6]));
    v.level = uint8_t(est);
    v.required_level = uint8_t(required_level_for(est));
    v.price = item_worth(b, v, category, d);
    out.made = true;
    out.make_level = item_level;
    out.values = v;
    return out;
}

// ---- Beute ------------------------------------------------------------------------------------------------

int roll_quality_key(const Balance& b, Random& r, int bonus, float weighting) {
    const int u = r.roll(1, 10000);
    const float m = 1.0f + float(std::min(bonus, 700)) / 100.0f;
    const float g = 10.0f * ((1.0f - 0.15f) * weighting + 0.15f);
    int sum = 0;
    for (int k = 0; k < 18; ++k) {
        uint32_t w = 0;
        for (const BalancePair& p : b.table().quality_weights)
            if (int(p.key) == k) w = p.value;
        // NOLINTNEXTLINE(bugprone-incorrect-roundings): floor(w m g + 0,5) wie die Exe, nie negativ.
        sum += static_cast<int>(float(w) * (k == 16 ? 1.0f : m) * g + 0.5f);
        if (u < sum) return k;
    }
    return 17;
}

int drop_lo_level(int creature_level, int off_level_proz, int base_off_level) {
    return static_cast<int>(
        std::floor(float(creature_level - base_off_level) / (1.0f + float(off_level_proz) / 100.0f)));
}

int drop_item_level(Random& r, int key, int creature_level, int off_level_proz, int base_off_level) {
    const int lo = drop_lo_level(creature_level, off_level_proz, base_off_level);
    const int hi = static_cast<int>(std::floor(double(1.05f) * double(lo) + 0.5));  // x87: 1,05f knapp darunter
    // "Mindestens 1" würfelt im Original zweimal (items.md "A pass: making the item"): ist der erste Wurf unter 1,
    // wird es 1, sonst gilt ein zweiter Wurf, auch wenn der unter 1 liegt.
    const auto at_least_one = [&r](int a, int b) { return r.roll(a, b) < 1 ? 1 : r.roll(a, b); };
    if (key >= 2 && key <= 15) return at_least_one(lo, hi);
    if (key == 16) return std::max(1, lo);
    return at_least_one(lo / 2, lo);
}

uint32_t roll_potion(Random& r, Difficulty d, int first_row, bool healing) {
    static const uint32_t rows[6][3] = {{5169, 5143, 5138}, {5169, 5143, 5138}, {5168, 5142, 5137},
                                        {5170, 5144, 5139}, {5172, 5146, 5141}, {5171, 5145, 5140}};
    const int row = r.below(1000) < 601 ? 5 : r.roll(first_row, 4);
    int col = 2;
    if (d == Difficulty::Bronze)
        col = 0;
    else if (d == Difficulty::Silver)
        col = r.below(2);
    else if (d == Difficulty::Gold)
        col = 1 + r.below(2);
    return rows[healing ? 5 : row][col];
}

namespace {

// Kann der Held das Stück eines Typs benutzen (0x54ABE0)?
bool wearable(const LootTables& t, int category, uint32_t type, const RequirementInput& who) {
    const WeaponRecord* w = t.data().weapons.find(type);
    if (!w) return false;
    if (category == cat::Weapon && !class_may_wield(who.hero_class, w->weapon_kind, type)) return false;
    return check_requirements(w->values, who) == RequirementResult::Ok;
}

// want_class und skip_record_levels hat der Aufrufer schon gewürfelt (0x55A54C..0x55A6C6, 0x55A70A..0x55A754).
uint32_t pick_type(const LootTables& t, Random& r, int category, int level, int quality, int hero_class,
                   bool want_class, bool skip_record_levels, const RequirementInput* wearer, int weapon_kind = -1) {
    std::vector<uint32_t> ok;
    const uint32_t bit = hero_class_bit(hero_class);
    // level ist die Stufe der toten Kreatur: Wort 39 höchstens die bei 28 gehaltene Stufe plus Zittern und höchstens
    // die Stufe selbst. Das Zittern würfelt jeder Kandidat neu (0x5C81ED): zwei Würfe bis zu einem Drittel der
    // gehaltenen Stufe, höchstens je 3, das Produkt bleibt ungedeckelt. Die Untergrenze der Exe für +0x99,
    // floor(h / 2 - 15), ist bei h bis 28 immer 0 und fehlt hier.
    const int held = std::min(level, 28);
    const int third = std::min(3, held / 3);
    const bool any_level = skip_record_levels || category == 30 || category == 31;
    for (const LootCandidate& c : t.candidates(category)) {
        const int most = held + (held > 5 ? r.roll(1, third) * r.roll(1, third) : 1);
        if (weapon_kind >= 0) {
            const WeaponRecord* w = t.data().weapons.find(c.type);
            if (!w || w->weapon_kind != weapon_kind) continue;
        }
        if (c.left_out || c.min_level > most || c.min_level > level || c.drop_quality > quality) continue;
        if (!any_level && (c.required_level >= most || c.record_level >= most)) continue;
        if (want_class && c.class_bits != 0 && !(c.class_bits & bit)) continue;
        ok.push_back(c.type);
    }
    if (ok.empty()) return 0;
    const auto draw = [&ok, &r] { return ok[size_t(r.below(int(ok.size())))]; };
    // Letzter Zug (0x5C867D..0x5C8930): mit gefragter Klasse in einem von zwei Fällen sofort; sonst in einem von zwei
    // Fällen bis zu drei Würfe, bis der Held das Stück benutzen kann, der dritte gilt in jedem Fall.
    if ((r.below(2) != 0 && want_class) || r.below(2) == 0 || !wearer) return draw();
    uint32_t type = 0;
    for (int i = 0; i < 3; ++i) {
        type = draw();
        if (wearable(t, category, type, *wearer)) break;
    }
    return type;
}

// Trank oder Rune: nicht weiter gemacht, mit dem Wertesatz ihres Typs.
DropItem plain_item(const LootTables& t, DropItem::Kind kind, uint32_t type, int category) {
    DropItem d;
    d.kind = kind;
    d.type = type;
    d.category = category;
    if (const WeaponRecord* w = t.data().weapons.find(type))
        d.values = w->values;
    else
        d.values.type = type;
    return d;
}

}  // namespace

uint32_t choose_item_type(const LootTables& t, Random& r, int category, int level, int quality, int hero_class,
                          const RequirementInput* wearer, int weapon_kind) {
    return pick_type(t, r, category, level, quality, hero_class, hero_class != 0, false, wearer, weapon_kind);
}

const std::vector<uint32_t>& rune_types() {
    static const std::vector<uint32_t> v(std::begin(kRunes), std::end(kRunes));
    return v;
}

float rune_factor(const Balance& b, const DropContext& c) {
    // Platz von RunenProLevel je Heldentyp (Sprungtabelle 0x559BC8): Reihenfolge G, S, E, D, M, V, T, Z.
    static const int key[9] = {1, 0, 4, 3, 2, 5, 5, 7, 6};
    const bool strong = c.boss || c.champion;
    const float most = b.f(bal::RuneChanceFactorMax);
    const float carried = float(c.runes_carried) / b.f(bal::RuneInventoryFactor) + float(c.art_levels);
    float r = most;
    if (carried > 0 && c.hero_class >= 1 && c.hero_class <= 9) {
        const double x = double(b.f(bal::RunenProLevel, key[c.hero_class - 1])) * double(std::max(1, c.hero_level)) /
                         double(carried);
        double v = x * x * x * x;
        if (x > 1 || strong)
            v *= x;
        else
            v *= double(level_weighting(b, c.creature_level, c.hero_level));
        r = float(std::min(std::max(v, double(0.01f)), double(most)));
    }
    return strong ? r * b.f(bal::RunesPerBoss) : r;
}

std::vector<DropItem> roll_drops(const LootTables& t, Random& r, const DropContext& c) {
    std::vector<DropItem> out;
    const Balance b = t.balance();
    const DifficultyRules dr = difficulty_rules(b, c.difficulty);
    const int e = bronze_level(c.creature_level, dr.off_level_proz, dr.base_off_level);
    const float ratio = float(e + 9) / float(c.hero_level + 9);
    const float weighting = level_weighting(b, e, c.hero_level);
    const bool too_weak = ratio < 1.1f && weighting <= 0.04f;
    int n = b.i(bal::WurfAnzahl);
    int bonus = 0;
    if (c.champion) {
        bonus = b.i(bal::ITBonusChamp);
        if (!too_weak) n += r.roll(1, b.i(bal::ITThrowCountBonusChamp));
    }
    if (c.boss) {
        bonus += b.i(bal::ITBonusBoss);
        if (!too_weak) n += r.roll(1, b.i(bal::ITThrowCountBonusBoss));
    }
    if (c.player_kill) {
        bonus = static_cast<int>(float(bonus) + 0.5f * survival_curve(c.fight_minutes));
        bonus = static_cast<int>(float(bonus) + std::sqrt(100.0f * float(std::max(0, c.luck))));
    }
    const float quality_g = ratio >= b.f(bal::ObereEXPVoll) ? 1.0f : weighting;
    for (int call = 0; call < n; ++call) {
        int p = static_cast<int>(b.f(bal::WurfWarsch));
        if (c.boss || c.champion) p = static_cast<int>(float(p) * b.f(bal::WurfBoss));
        const float greed = c.greed >= 1 ? 10.0f + 180.0f * (1.0f - 1.0f / (1.0f + float(c.greed - 1) / 100.0f)) : 0.0f;
        p = static_cast<int>(float(p) * (100.0f + greed) / 100.0f);
        // SetDrop (0x4B06D0): trifft rand() % 100 + 1 die Chance, macht jeder Durchgang dieses Aufrufs den Gegenstand.
        if (c.script_item && r.below(100) + 1 <= c.script_chance) {
            const GameData& g = t.data();
            if (c.script_item < g.items.size()) {
                for (; p > 0; p -= 1000) {
                    DropItem forced =
                        plain_item(t, DropItem::Item, c.script_item, g.items[size_t(c.script_item)].category());
                    // Ein erzwungener Einzigartiger oder ein Setteil kommt angehoben.
                    if (t.sets().set_of(c.script_item) || (forced.values.flags & 0xF0000u) == 0xF0000u)
                        forced.values = raised_item(
                            t, c.script_item, drop_lo_level(c.creature_level, dr.off_level_proz, dr.base_off_level),
                            c.difficulty);
                    out.push_back(forced);
                }
            }
        }
        while (p > 0) {
            const bool makes = r.below(1000) < p;
            p -= 1000;
            if (!makes) continue;
            if (c.creature_type > 16 && c.exp_b != 0)
                bonus = static_cast<int>(float(bonus) * std::sqrt(40.0f * float(c.exp_b)) / 40.0f);
            int key = roll_quality_key(b, r, bonus, quality_g);
            // Art des Gegenstands (selbst gelesen, 0x55A391..0x55A75F); die Würfe fallen auch dort, wo die Klasse
            // der Kreatur ihr Ergebnis verwirft.
            if (r.below(1000) < b.i(bal::DropSaft)) {
                out.push_back(plain_item(t, DropItem::Potion, roll_potion(r, c.difficulty), cat::Potion));
                continue;
            }
            const bool ghost = c.creature_class == 11;
            if (c.creature_class != 6 && !(c.memory && c.memory->last_rune == c.creature_id)) {
                const int roll = r.below(1000);
                if (double(roll) < double(rune_factor(b, c)) * double(b.f(bal::UpgradeDrop))) {
                    if (c.memory) c.memory->last_rune = c.creature_id;
                    const uint32_t rune = kRunes[r.below(123)];
                    const GameData& g = t.data();
                    // Hasen (516), 592, 593 und eine Rune ohne Kampfkunst geben stattdessen einen Trank.
                    if (c.creature_type == 516 || c.creature_type == 592 || c.creature_type == 593 ||
                        rune >= g.items.size() || g.items[rune].rune() == 0)
                        out.push_back(plain_item(t, DropItem::Potion, roll_potion(r, c.difficulty), cat::Potion));
                    else
                        out.push_back(plain_item(t, DropItem::Rune, rune, g.items[rune].category()));
                    continue;
                }
            }
            bool gold = r.below(1000) < b.i(bal::DropGold) || c.creature_class == 6;
            if (!gold) gold = r.below(1000) < 600 && ghost;
            DropItem d;
            if (gold) {
                d.kind = DropItem::Gold;
                d.type = gold_pile_type(r, c.creature_level);
                d.gold = gold_amount(b, r, c.creature_level);
                out.push_back(d);
                continue;
            }
            int category = 0;
            bool want_class = false, skip_record_levels = false;
            if (r.below(1000) < b.i(bal::DropWaffe) && !ghost) {
                category = cat::Weapon;
                skip_record_levels = r.below(3) != 0;
                want_class = r.below(2) == 0;
            } else if (r.below(1000) < b.i(bal::DropRuestung) && !ghost) {
                static const int armour[11] = {6, 13, 17, 18, 19, 21, 22, 23, 24, 25, 29};
                skip_record_levels = r.below(3) != 0;
                category = armour[r.below(11)];
                if (category == 29) category = armour[r.below(11)];  // Zaumzeug wird neu gezogen
                want_class = r.below(2) == 0;
            } else if (!(c.memory && c.memory->last_jewel == c.creature_id)) {
                if (c.memory) c.memory->last_jewel = c.creature_id;
                category = r.below(3) == 1 ? cat::Amulet : cat::Ring;
                want_class = r.below(2) == 0;
            }
            d.rolled_category = category;
            const int q_type = key >= 2 && key <= 15 ? 16 - key : 0;
            // Erst der Typ nach der Stufe der Kreatur, dann die Itemstufe nach dem Schlüssel.
            RequirementInput who;
            who.hero_class = c.hero_class;
            who.level = c.hero_level;
            who.skills = c.hero_skills;
            uint32_t type = category ? pick_type(t, r, category, c.creature_level, q_type, c.hero_class, want_class,
                                                 skip_record_levels, &who)
                                     : 0;
            if (type == 0) {
                type = 1712;
                category = cat::Weapon;
            }
            d.kind = DropItem::Item;
            // Schlüssel 1 ein Setteil (vor dem Machen gewählt), Schlüssel 0 ein Einzigartiger der Familie; beide nur
            // angehoben. Sonst gilt Schlüssel 2: R(lo, hi) und der Macher mit dem Schlüssel 14.
            uint32_t special = 0;
            if (key == 1) {
                special = roll_set_piece(t, r, c.hero_class, c.hero_level, c.worn);
                if (!special) key = 2;
            } else if (key == 0) {
                special = roll_unique(t, r, type, c.hero_level);
                if (!special) key = 2;
            }
            if (special) {
                const int lo = drop_lo_level(c.creature_level, dr.off_level_proz, dr.base_off_level);
                d.type = special;
                d.category = t.data().items[special].category();
                d.quality_key = key;
                d.values = raised_item(t, special, lo, c.difficulty);
                d.level = d.values.level;
                out.push_back(d);
                continue;
            }
            const int level = drop_item_level(r, key, c.creature_level, dr.off_level_proz, dr.base_off_level);
            d.type = type;
            d.category = category;
            d.quality_key = key;
            d.level = level;
            d.values = make_item(t, r, type, level, c.difficulty).values;
            out.push_back(d);
        }
    }
    return out;
}

std::vector<DropItem> kill_drops(const LootTables& t, Random& r, const DropContext& c) {
    // 0x533C9D draws even with the shipped threshold of zero (Balance +0x7A8).
    r.roll(0, 1000);
    auto out = roll_drops(t, r, c);
    const Balance b = t.balance();
    // 0x5346BE after the ordinary drops. Row five is always a healing potion.
    constexpr bool kHealing = true;
    if (c.player_kill && r.roll(0, 99) < item_chance(b, 868, c.alchemy))
        out.push_back(plain_item(t, DropItem::Potion, roll_potion(r, c.difficulty, 0, kHealing), cat::Potion));
    return out;
}

}  // namespace sacred::rules
