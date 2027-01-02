#include "rules/item_quality.h"

#include <algorithm>
#include <cmath>

#include "gamedata/weapons.h"
#include "rules/character.h"
#include "rules/item_rules.h"
#include "rules/magic_bonus.h"

namespace sacred::rules {

namespace {

constexpr int kSlots = 8;
constexpr uint32_t kRareSlot = 0x10E4;   // Balance.bin, f32[3] for a bronze, silver and gold socket: 0.1 each
constexpr uint32_t kFillerEffect = 820;  // what an item without a magic bonus gets into its first slot
constexpr int kMostQuality = 14;         // 15 is for uniques
constexpr float kSmallestStep = 0.01f;   // 0x890C08
constexpr float kNoLevel = 1e-5f;        // 0x890C04
constexpr uint32_t kFightingClasses = 0x2A;
constexpr uint32_t kDwarfBit = 0x400000, kDaemonBit = 0x800000;

int whole(double x) {
    return static_cast<int>(x);
}

// One step and the most of an effect at the level of the item. No step: the effect has no value to grow.
struct Scale {
    double most = 0, step = 0;
    bool by_level = false;
};

class QualityPass {
public:
    QualityPass(const Balance& b, Random& r, const QualityItem& item, ItemValues& v)
        : b_(b), r_(r), item_(item), v_(v) {
        for (const BalanceItemList& l : b.table().item_lists)
            if (l.key == family()) family_rows_ = &l.rows;
    }

    void run();

private:
    struct Share {
        int slot, steps;
    };

    uint32_t family() const { return (v_.flags >> 8) & 0xFF; }
    bool jewel() const { return item_.category == cat::Ring || item_.category == cat::Amulet; }
    bool for_all_classes() const { return (v_.flags & kAllHeroesMask) == kAllHeroesMask; }
    bool horse_gear() const {
        return item_.category == 29 || (v_.type >= 3197 && v_.type <= 3204) || (v_.type >= 3245 && v_.type <= 3259);
    }
    bool ranged() const {
        const int k = item_.weapon_kind;
        return item_.category == cat::Weapon && (k == 7 || k == 12 || k == 13 || k == 14);
    }
    uint32_t effect(int slot) const { return v_.bonus_effect[slot] & 0xFFFF; }

    double weight(int slot) const;
    Scale level_scale(uint32_t effect) const;
    int fresh_quality();
    float sockets();
    void clear_bonuses(int first);
    std::vector<Share> share_out(int steps, float cost);
    std::vector<BonusKind> draw_kinds(size_t count, int wanted, BonusKind first);
    BonusKind other_kind(int kinds, BonusKind first, const std::vector<BonusKind>& drawn);
    void spend_rest(int rest, float cost, int multiplier_slot, BonusKind first);
    bool slip_in(BonusKind kind, int steps);

    bool pays(uint32_t effect, int steps) const;
    int grow(int slot, int steps);

    bool give(BonusKind kind, int slot, int steps);
    bool take(int slot, uint32_t effect, int steps);
    bool give_element(BonusKind kind, int slot, int steps);
    bool give_art(int slot, int steps);
    bool give_skill(int slot, int steps);
    bool give_special(int slot, int steps);
    uint32_t regeneration();
    uint32_t attribute();
    uint32_t art_list();
    uint32_t draw(const std::vector<uint32_t>& from) { return from[size_t(r_.roll(0, int(from.size()) - 1))]; }
    // The original removes the drawn element first and then reads its place: the next one, or the last itself.
    uint32_t draw_out(std::vector<uint32_t>& from);

    const Balance& b_;
    Random& r_;
    const QualityItem& item_;
    ItemValues& v_;
    const std::vector<BalanceItemRow>* family_rows_ = nullptr;
    float quality_ = 0;
};

// ---- Worth of a bonus -------------------------------------------------------------------------------------

// A bonus for one class or against one kind of opponent weighs less, and one of a ring by its own factor.
double QualityPass::weight(int slot) const {
    const int condition = v_.bonus_condition[slot];
    float w = condition & 0x0F00 ? b_.f(bal::RareDurch) : 1.0f;
    const int opponent = condition & 0xFF;
    if (opponent) w *= b_.f(opponent == 1 ? bal::RareHeroReiter : bal::RareGegen);
    return jewel() ? double(w) * double(b_.effect_record(effect(slot), 5)) : double(w);
}

Scale QualityPass::level_scale(uint32_t effect) const {
    const float per_level = b_.effect_record(effect, 2), step = b_.effect_record(effect, 4);
    if (per_level < kNoLevel) return {b_.effect_record(effect, 3), step, false};
    const double level = v_.level + 9;
    return {level * double(per_level), level * double(step), true};
}

// The quality of what the maker rolled (0x42BF40). The first slot counts for a ring, an amulet and a special effect.
int QualityPass::fresh_quality() {
    float sum = 0;
    for (int s = 0; s < kSlots; ++s) {
        const uint32_t e = effect(s);
        if (!e || (s == 0 && !jewel() && (e < 840 || e > 870))) continue;
        const bool scaled = (v_.bonus_effect[s] & 0xFF0000) != 0;
        const Scale scale = scaled ? Scale{b_.effect_record(e, 0), b_.effect_record(e, 1), false} : level_scale(e);
        const double w = weight(s);
        const double most = scale.by_level ? double(whole(scale.most / w)) : double(whole(scale.most)) / w;
        if (double(v_.bonus_value[s]) > most) v_.bonus_value[s] = int16_t(whole(scale.most / w + 0.5));
        if (v_.bonus_value[s] == 0) v_.bonus_value[s] = 1;
        if (scale.step > double(kSmallestStep))
            sum = float(std::max(double(v_.bonus_value[s]) * w / scale.step + 0.5, 1.0) + double(sum));
    }
    int index = 0;
    for (const BalancePair& p : b_.table().quality_passes) {
        if (float(p.value) >= sum) return std::max(index - 1, 0);
        ++index;
    }
    return kMostQuality;
}

// Raises the value of a slot by so many steps and answers what it is worth then, in steps (0x5D1370).
int QualityPass::grow(int slot, int steps) {
    const uint32_t e = effect(slot);
    const double w = weight(slot) * double(difficulty_divisor(item_.difficulty));
    const float fixed = b_.effect_record(e, 1);
    // Chosen by the record, not by the attribute of the bonus (an oddity of the original).
    const Scale scale = fixed > kSmallestStep ? Scale{b_.effect_record(e, 0), fixed, false} : level_scale(e);
    int16_t& value = v_.bonus_value[slot];
    int worth = 0;
    if (fixed > kSmallestStep || b_.effect_record(e, 4) > kSmallestStep) {
        const double most = scale.most / w;
        if (scale.by_level && value > whole(most)) value = int16_t(whole(most));
        const double more = std::min(most, double(float(steps * scale.step / w)));
        value = int16_t(whole(value + std::max(more + 0.5, 1.0)));
        worth = whole(value / scale.step * w + 0.5);
    }
    if (value == 0) value = 1;
    return worth;
}

// Are the steps enough for one unit of the effect (0x5D1660)?
bool QualityPass::pays(uint32_t effect, int steps) const {
    const uint32_t e = effect & 0xFFFF;
    const double g = jewel() ? double(b_.effect_record(e, 5)) : 1.0;
    if (effect & 0xFFFF0000) {
        const float step = b_.effect_record(e, 1);
        return step <= kSmallestStep || double(steps) >= double(float(g / double(step)));
    }
    if (b_.effect_record(e, 4) <= kSmallestStep) return true;
    const Scale scale = level_scale(e);
    return double(steps) >= double(float(scale.by_level ? 1.0 / scale.step / g : g / scale.step));
}

// ---- The effect of a slot by its kind (0x5D1750) ------------------------------------------------------------

bool QualityPass::take(int slot, uint32_t effect, int steps) {
    if (!pays(effect, steps)) return false;
    v_.bonus_effect[slot] = effect;
    return true;
}

uint32_t QualityPass::draw_out(std::vector<uint32_t>& from) {
    const size_t i = size_t(r_.roll(0, int(from.size()) - 1));
    const uint32_t drawn = from[i];
    from.erase(from.begin() + long(i));
    return i < from.size() ? from[i] : drawn;
}

// Damage or its multiplier, of a kind the item has: every kind is tried, the last that pays stays.
bool QualityPass::give_element(BonusKind kind, int slot, int steps) {
    const bool multiplier = kind == BonusKind::Multiplier;
    std::vector<uint32_t> effects;
    bool resists = false;
    for (int k = 0; k < kDamageKinds; ++k) {
        resists = resists || v_.resist[k] != 0;
        if (v_.damage_max[k] != 0 || v_.resist[k] != 0) effects.push_back(uint32_t((multiplier ? 805 : 801) + k));
    }
    bool given = false;
    while (!effects.empty()) {
        uint32_t e = draw_out(effects);
        if (!multiplier) {
            int attribute = r_.below(6) + 1;
            if (attribute == 5 && (v_.flags & kFightingClasses)) {
                attribute = r_.below(5) + 1;
                if (attribute > 4) attribute = 6;
            }
            e |= uint32_t(attribute) << 16;
        }
        if (!take(slot, e, steps)) continue;
        if (resists) v_.bonus_condition[slot] = 0x8000;
        given = true;
    }
    return given;
}

uint32_t QualityPass::regeneration() {
    const bool fighter = (v_.flags & (kFightingClasses | kDwarfBit)) != 0 && !for_all_classes();
    if (fighter || family() == 6) return 814;
    if ((v_.flags & hero_class_bit(kMage)) && !for_all_classes()) return 813;
    return 813u + uint32_t(r_.below(2));
}

uint32_t QualityPass::attribute() {
    const uint32_t e = 815u + uint32_t(r_.below(6));
    const bool fighter = (v_.flags & (kFightingClasses | kDwarfBit)) != 0 && !for_all_classes();
    if ((e != 819 || !fighter) && family() != 6) return e;
    return r_.below(5) < 4 ? 815u + uint32_t(r_.below(4)) : 820u;
}

// The list of arts for the classes of the item, 0 for the Dwarf and the Daemon.
uint32_t QualityPass::art_list() {
    const bool second = r_.below(2) != 0;
    if (for_all_classes()) {
        if (!ranged() || v_.skill != 7) return second ? 14 : 15;
        const bool other = r_.below(2) != 0;
        return second ? (other ? 19 : 17) : (other ? 20 : 18);
    }
    static const struct {
        int hero_type;
        uint32_t first, second;
    } lists[] = {{kGladiator, 16, 16}, {kWoodElf, 20, 19},      {kDarkElf, 21, 22},
                 {kMage, 25, 25},      {kVampiressDay, 24, 23}, {kSeraphim, 18, 17}};
    for (const auto& l : lists)
        if (v_.flags & hero_class_bit(l.hero_type)) return second ? l.second : l.first;
    return 0;
}

bool QualityPass::give_art(int slot, int steps) {
    const std::vector<uint32_t>& list = bonus_list(art_list());
    if (list.empty()) return false;
    const uint32_t e = draw(list);
    if (!take(slot, e, steps)) return false;
    v_.bonus_condition[slot] = uint16_t(v_.bonus_condition[slot] | art_condition(v_, e));
    return true;
}

// A skill of one of the item's classes, for a weapon only those its family names.
bool QualityPass::give_skill(int slot, int steps) {
    static const struct {
        uint32_t class_bit, list;
    } lists[] = {{0x2, 6}, {0x10, 9}, {0x8, 8}, {0x4, 7}, {0x20, 11}, {0x1, 10}, {kDwarfBit, 12}, {kDaemonBit, 13}};
    std::vector<uint32_t> own;
    for (const auto& l : lists)
        if (v_.flags & l.class_bit) own.push_back(l.list);
    if (own.empty()) return false;
    std::vector<uint32_t> skills = bonus_list(draw(own));
    const auto unfit = [this](uint32_t skill) {
        if (item_.category == cat::Shield) return skill == 605;
        if (item_.category != cat::Weapon) return false;
        if (!family_rows_) return true;
        const int s = int(skill);
        return std::none_of(family_rows_->begin(), family_rows_->end(),
                            [s](const BalanceItemRow& row) { return row.a == s || (row.a < s && s <= row.b); });
    };
    skills.erase(std::remove_if(skills.begin(), skills.end(), unfit), skills.end());
    return !skills.empty() && take(slot, draw(skills), steps);
}

// A special effect of the item's family: drawn until one pays.
bool QualityPass::give_special(int slot, int steps) {
    if (!family_rows_) return false;
    const auto allowed = [this](int e) {
        switch (e) {
            case 844:
                return (v_.flags & kFightingClasses) == 0;
            case 845:
                return (v_.flags & 0x4) == 0;
            case 850:
                return (v_.flags & 0x20) != 0;
            case 851:
                return (v_.flags & 0x20) == 0;
            default:
                return e != 858 && (e < 860 || e > 863);
        }
    };
    std::vector<uint32_t> effects;
    for (const BalanceItemRow& row : *family_rows_)
        if (row.a >= 840 && row.b < 870)  // a single effect has b = -1 and is passed over, as in the original
            for (int e = row.a; e <= row.b; ++e)
                if (allowed(e)) effects.push_back(uint32_t(e));
    while (!effects.empty())
        if (take(slot, draw_out(effects), steps)) return true;
    return false;
}

bool QualityPass::give(BonusKind kind, int slot, int steps) {
    v_.bonus_condition[slot] = 0;
    switch (kind) {
        case BonusKind::Damage:
        case BonusKind::Multiplier:
            return give_element(kind, slot, steps);
        case BonusKind::AttackDefense:
            return take(slot, 809u + uint32_t(r_.below(2)), steps);
        case BonusKind::Speed:
            return take(slot, 811u + uint32_t(r_.below(2)), steps);
        case BonusKind::Regeneration:
            return take(slot, regeneration(), steps);
        case BonusKind::Attribute:
            return take(slot, attribute(), steps);
        case BonusKind::Art:
            return give_art(slot, steps);
        case BonusKind::Skill:
            return give_skill(slot, steps);
        case BonusKind::Special:
            return give_special(slot, steps);
    }
    return false;
}

// ---- The pass ---------------------------------------------------------------------------------------------

// Rolls the sockets; each makes a step of the quality dearer. Answers the cost of a step.
float QualityPass::sockets() {
    const std::vector<int> kinds =
        roll_sockets(b_, r_, family_max_sockets(b_, int(family())), item_.category, item_.difficulty, item_.merchant);
    float cost = 1.0f;
    for (size_t i = 0; i < kinds.size() && i < kSlots; ++i) {
        v_.sockets[i] = uint8_t(kinds[i]);
        cost += b_.f(kRareSlot, kinds[i] - 1);
    }
    return cost;
}

void QualityPass::clear_bonuses(int first) {
    for (int s = first; s < kSlots; ++s) {
        v_.bonus_condition[s] = 0;
        v_.bonus_effect[s] = 0;
        v_.bonus_value[s] = 0;
    }
}

// Shares the steps out to slots from the second on. A ring, an amulet and the horse's gear put all into one.
std::vector<QualityPass::Share> QualityPass::share_out(int steps, float cost) {
    if (jewel() || horse_gear()) return {{1, steps}};
    std::vector<Share> out;
    for (float rest = float(steps); rest > 0;) {
        bool taken = false;
        for (Share& s : out) {
            if (r_.below(100) >= 50 && out.size() != 4) continue;
            ++s.steps;
            rest -= cost;
            taken = true;
        }
        if (taken) continue;
        out.push_back({int(out.size()) + 1, 1});
        rest -= cost;
    }
    return out;
}

BonusKind QualityPass::other_kind(int kinds, BonusKind first, const std::vector<BonusKind>& drawn) {
    for (;;) {
        const BonusKind k = BonusKind(r_.below(kinds));
        if (k != first && std::find(drawn.begin(), drawn.end(), k) == drawn.end()) return k;
    }
}

std::vector<BonusKind> QualityPass::draw_kinds(size_t count, int wanted, BonusKind first) {
    std::vector<BonusKind> kinds;
    if (horse_gear()) return {other_kind(4, first, kinds)};
    if (jewel() && r_.below(100) < 50) return {BonusKind::Special};
    for (size_t i = 0; i < count; ++i) {
        // 20 per mille a point of the quality asked for (q 1000 / (2 map[14])).
        const bool special =
            i == 0 && !jewel() &&
            float(wanted) * 1000.0f / float(2 * wanted_quality(b_, kMostQuality)) > float(r_.below(1000));
        kinds.push_back(special ? BonusKind::Special : other_kind(8, first, kinds));
    }
    std::sort(kinds.begin(), kinds.end());
    return kinds;
}

// Puts a bonus without a value into the second slot and moves the others down.
bool QualityPass::slip_in(BonusKind kind, int steps) {
    const uint16_t condition = v_.bonus_condition[1];
    const uint32_t effect = v_.bonus_effect[1];
    const int16_t value = v_.bonus_value[1];
    if (!give(kind, 1, steps)) return false;
    for (int s = 6; s > 2; --s) {
        v_.bonus_condition[s] = v_.bonus_condition[s - 1];
        v_.bonus_effect[s] = v_.bonus_effect[s - 1];
        v_.bonus_value[s] = v_.bonus_value[s - 1];
    }
    v_.bonus_condition[2] = condition;
    v_.bonus_effect[2] = effect;
    v_.bonus_value[2] = value;
    v_.bonus_value[1] = 0;
    return true;
}

// What the bonuses left over goes into the damage of the item.
void QualityPass::spend_rest(int rest, float cost, int multiplier_slot, BonusKind first) {
    int slot = multiplier_slot, steps = rest;
    if (slot < 0) {
        steps = whole(float(rest) / cost);
        if (first == BonusKind::Multiplier) {
            // The first slot multiplies already: it grows, beside a damage bonus.
            slot = 0;
            if (bonus_kind(effect(1)) != BonusKind::Damage && !slip_in(BonusKind::Damage, rest)) return;
        } else {
            slot = 1;
            if (!slip_in(BonusKind::Multiplier, rest)) return;
        }
    }
    if (effect(slot)) quality_ += float(grow(slot, steps));
}

void QualityPass::run() {
    quality_ = float(wanted_quality(b_, fresh_quality()));
    const float cost = sockets();
    quality_ *= cost;
    const int wanted = wanted_quality(b_, item_.key);
    if (wanted == 0) {
        clear_bonuses(jewel() ? 0 : 1);
    } else if (float(wanted) > quality_) {
        if (v_.bonus_effect[0] == 0) {
            v_.bonus_effect[0] = kFillerEffect;
            v_.bonus_value[0] = 1;
        }
        const BonusKind first = bonus_kind(effect(0));
        const std::vector<Share> shares = share_out(whole(float(wanted) - quality_), cost);
        const std::vector<BonusKind> kinds = draw_kinds(shares.size(), wanted, first);
        int failed = 0, multiplier_slot = -1;
        for (size_t i = 0; i < shares.size() && quality_ < float(wanted); ++i) {
            const int slot = std::max(1, shares[i].slot - failed);
            if (kinds[i] == BonusKind::Multiplier) multiplier_slot = slot;
            if (!give(kinds[i], slot, shares[i].steps)) {
                ++failed;
                continue;
            }
            v_.bonus_value[slot] = 0;
            quality_ += float(grow(slot, shares[i].steps)) * cost + 0.5f;
        }
        const int rest = whole(float(wanted) - quality_);
        if (rest > 0) spend_rest(rest, cost, multiplier_slot, first);
    }
    v_.flags = (v_.flags & ~0xF0000u) | uint32_t(whole(std::min(quality_, float(kMostQuality)))) << 16;
}

}  // namespace

int wanted_quality(const Balance& b, int key) {
    for (const BalancePair& p : b.table().quality_passes)
        if (int(p.key) == key) return int(p.value);
    return 0;
}

BonusKind bonus_kind(uint32_t effect) {
    if (effect >= 805 && effect <= 808) return BonusKind::Multiplier;
    if (effect == 809 || effect == 810) return BonusKind::AttackDefense;
    if (effect == 811 || effect == 812) return BonusKind::Speed;
    if (effect == 813 || effect == 814) return BonusKind::Regeneration;
    if (effect >= 815 && effect <= 820) return BonusKind::Attribute;
    if (effect <= 200 || (effect >= 1000 && effect <= 1200)) return BonusKind::Art;
    if (effect >= 600 && effect <= 798) return BonusKind::Skill;
    if (effect >= 840 && effect <= 869) return BonusKind::Special;
    return BonusKind::Damage;
}

void roll_quality(const Balance& b, Random& r, const QualityItem& item, ItemValues& v) {
    if (item.category == cat::Book) return;
    QualityPass(b, r, item, v).run();
}

}  // namespace sacred::rules
