#include "rules/horses.h"

#include <algorithm>
#include <cmath>

namespace sacred::rules {
namespace {

// Abschneiden wie _ftol der Exe (0x84A1F4), mit Zahlen im Bereich von 32 Bit.
uint32_t trunc_u32(double v) {
    if (!(v > 0)) return 0;
    if (v >= 4294967295.0) return 0xFFFFFFFFu;
    return uint32_t(v);
}

}  // namespace

int horse_class(int stored) {
    return stored == 0 ? 1 : stored;
}

HorseRow horse_row(const BalanceTable& t, int cls) {
    HorseRow r;
    for (const BalanceHorse& h : t.horses) {
        if (h.key != cls) continue;
        r.pace = h.values[0];
        r.trample_most = h.values[1];
        r.trample_damage = h.values[2];
        r.health_a = h.values[3];
        r.health_b = h.values[4];
        r.regeneration = h.values[5];
        r.riding = h.values[6];
        break;
    }
    return r;
}

int horse_class_text(int cls) {
    return 9069 + std::min(std::max(cls, 0), 9);
}

uint32_t horse_base_price(const BalanceTable& t, int cls, int level) {
    const uint32_t l = uint32_t(level) & 0xFFFFu;
    if (cls < 1 || cls > kHorseClasses) return (5u * l + 50u) * 20u;
    // x = max(Stufe - 1, 1) in einfacher Genauigkeit geladen (0x42694B: fcom gegen 1,0), gerechnet auf der x87 mit 53
    // Bit.
    const double x = std::max(double(int(l) - 1), 1.0);
    const uint32_t at = bal::BasisPferd + 12u * uint32_t(cls - 1);
    const double a = double(t.f32(at)), b = double(t.f32(at + 4)), c = double(t.f32(at + 8));
    return trunc_u32(a + x * (b + c * x));
}

uint32_t horse_asking_price(uint32_t base, int trading_skill) {
    const double s = double(uint32_t(trading_skill) & 0xFFu);
    const uint32_t cut = trunc_u32(s * (double(base) * double(0.005f)));
    const uint32_t reduced = base - cut;  // vorzeichenlos wie die Exe (0x6BEC67)
    const uint32_t half = base >> 1;
    return reduced < half ? half : reduced;
}

uint32_t horse_sale_price(uint32_t asking) {
    return trunc_u32(double(asking) * 0.66);
}

uint32_t horse_heal_price(uint32_t price, uint32_t most, uint32_t shown) {
    if (most == 0 || shown >= most) return 0;
    const uint32_t per = price / most;  // ganzzahlig geteilt wie die Exe (0x6BECAE)
    const uint32_t heal = trunc_u32(double(per * (most - shown)) * double(0.25f));
    const double cap = double(price) * double(0.25f);
    return double(heal) > cap ? trunc_u32(cap) : heal;
}

bool horse_may_ride(const BalanceTable& t, int hero_type, int skill_riding, int cls) {
    if (hero_type == kDwarf) return false;
    return std::min(std::max(skill_riding, 0), 255) >= horse_row(t, cls).riding;
}

float horse_curve(float a, float x, float b, float c) {
    if (x < 1.0f) return 0.0f;
    const float share = 1.0f - 1.0f / ((x - 1.0f) / b + 1.0f);
    return (c - a) * share * 2.0f + a;
}

float riding_attack_factor(const Balance& b, int skill_riding) {
    const int s = std::min(std::max(skill_riding, 0), 255);
    const float off = float(b.i(bal::ReitenSkOff)), lev = float(b.i(bal::ReitenSKLev)),
                mw = float(b.i(bal::ReitenSKMW));
    return (horse_curve(off, float(s + 1), lev, mw) + 0.5f) * 0.01f;
}

float riding_health_factor(const BalanceTable& t, int cls, int horse_level, int rider_level) {
    const HorseRow r = horse_row(t, cls);
    const float share = std::min(1.0f, float(horse_level + 9) / float(rider_level + 9));
    return 1.0f + 0.01f * horse_curve(float(r.health_a), float(horse_level), 100.0f, float(r.health_b)) * share;
}

int riding_max_health(const BalanceTable& t, int max_health, int cls, int horse_level, int rider_level) {
    // NOLINTNEXTLINE(bugprone-incorrect-roundings): wie die Exe: 0,5 addieren und abschneiden (0x565D13)
    return int(double(riding_health_factor(t, cls, horse_level, rider_level)) * double(max_health) + 0.5);
}

bool art_on_horseback(uint8_t flags, bool ranged) {
    if ((flags & 2) != 0 && !ranged) return false;
    return (flags & 1) == 0;
}

int riding_skill_of(const CombatBlock& k) {
    for (const SkillSlot& s : k.skills)
        if (s.id == kSkillRiding) return std::min(std::max(s.level, 0), 255);
    return 0;
}

void apply_rider(const Balance& b, const RiderBonus& r, CombatBlock& k) {
    k.mounted = r.on;
    if (!r.on) return;
    // 0x57C549: der Faktor von A wird mit dem Reitfaktor gewichtet, A mit ihm (0x57C634, 0x57C62E).
    const float f = riding_attack_factor(b, riding_skill_of(k));
    k.attack_factor *= f;
    k.attack *= f;
    // 0x565D05: höchstes Leben mal Anteil des Pferdes, gerundet.
    k.max_health = riding_max_health(b.table(), k.max_health, r.cls, r.horse_level, k.level);
}

int horse_speed(const Balance& b, int creature_speed, int cls) {
    const HorseRow r = horse_row(b.table(), cls);
    const float f = float(double(r.pace) * double(0.01f));
    return int(double(creature_speed) * double(b.f(bal::GameSpeed)) * double(f));
}

}  // namespace sacred::rules
