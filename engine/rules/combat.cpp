#include "rules/combat.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace sacred::rules {

// ---- Grundkurve ------------------------------------------------------------------------------------------

float curve_exponent(float p, float c) {
    if (p >= 1.0f) p = 0.99f;
    if (p < 0.0f) p = 0.0f;
    c = std::max(c, -0.999f);
    return static_cast<float>(-std::log(1.0 - double(p)) / std::log(1.0 + double(c)));
}

float level_share(int levels_above) {
    return (1.0f + float(levels_above) / 100.0f) / 2.0f;
}

float combat_curve(float x, float y, float c, float p, float* share) {
    const double k = curve_exponent(p, c);
    const double ratio = std::fabs(y) > 0.001f ? double(x) / double(y) : 10000.0;
    const double w = 1.0 - 1.0 / std::pow(1.0 + ratio, k);
    if (share) *share = static_cast<float>(w);
    return static_cast<float>(double(x) * w);
}

float hit_chance(float attack, float defense) {
    if (attack <= 0) return 0;
    float w = 0;
    combat_curve(attack, defense, 1.0f, 0.5f, &w);
    return w;
}

bool roll_hit(Random& r, float chance) {
    return double(r.below(1001)) * double(0.001f) <= double(chance);
}

int hit_chance_percent(float attack, float defense) {
    return static_cast<int>(std::min(100.0f, 100.0f * hit_chance(attack, defense)));
}

float creature_defense(const Balance& b, const CombatBlock& c, Difficulty d) {
    const float rank = c.boss ? b.f(bal::VWFakBoss) : c.champion ? b.f(bal::VWFakChamp) : 1.0f;
    return c.defense * rank * difficulty_rules(b, d).proz_aw;
}

float damage_after_resistance(float damage, float resistance, float exponent) {
    if (damage <= 0) return 0;
    const double ratio = std::fabs(resistance) > 0.001f ? double(damage) / double(resistance) : 10000.0;
    return static_cast<float>(double(damage) * (1.0 - 1.0 / std::pow(1.0 + ratio, double(exponent))));
}

float roll_damage(Random& r, float min, float max, float step_max) {
    if (step_max >= 10000.0f) return (max - min) * float(r.below(101)) * 0.01f + min;
    const float scale = step_max < 100.0f ? 100.0f : step_max < 1000.0f ? 10.0f : 1.0f;
    // Produkt doppelt genau wie auf dem x87: 3,33f * 100 = 332,99999, also 332.
    int lo = static_cast<int>(double(min) * double(scale)), hi = static_cast<int>(double(max) * double(scale));
    if (lo < 0) lo = 0;
    if (hi < 0) hi = 1;
    if (lo > hi) std::swap(lo, hi);
    return float(r.range(lo, hi)) * (1.0f / scale);
}

float level_band_factor(const Balance& b, int level, bool spell) {
    const uint32_t w = spell ? bal::MagieAll : bal::WaffenAll;
    int i = 3;
    for (int k = 0; k < 3; ++k)
        if (b.i(bal::AllOverLv, k) <= level && level <= b.i(bal::AllOverLv, k + 1)) {
            i = k;
            break;
        }
    const int denom = level - b.i(bal::AllOverLv, i);
    if (denom == 0) return std::numeric_limits<float>::infinity();
    const float f = b.f(w, i) + (b.f(w, i + 1) - b.f(w, i)) / float(denom);
    if (!(f > 0)) return 1.0f;
    return f;
}

float player_damage_cap(int attacker_level_bronze, Difficulty d) {
    static const float m[kDifficulties] = {0.5f, 0.625f, 0.75f, 0.875f, 1.0f};
    return static_cast<float>(std::pow(6.0 * (double(attacker_level_bronze) + 9.0), 1.5) * 0.32258f * m[int(d)]);
}

float range_attack_factor(const Balance& b, float distance) {
    const float lo = float(b.i(bal::FernAWMin)), hi = float(b.i(bal::FernAWMax)), p = b.f(bal::FernAWProz);
    if (distance <= lo) return 1.0f;
    if (distance <= hi) return 1.0f - p * (distance - lo) / (hi - lo);
    return p;
}

namespace {
float knee(const Balance& b, int h) {
    if (h <= 10) return float(h + 6) / float(h + 9);
    if (h >= 92) return float(h - 6) / float(h + 9);
    return b.f(bal::UnterExpAnteil);
}
}  // namespace

float level_weighting(const Balance& b, int e, int h) {
    const float r = float(e + 9) / float(h + 9);
    const float t = knee(b, h);
    const float lower = b.f(bal::UnterExpVoll), upper = b.f(bal::ObereEXPVoll);
    float f;
    if (r <= t)
        f = 0.04f;
    else if (r < lower)
        f = (r - t) / (lower - t);
    else if (r <= upper)
        f = 1.0f;
    else
        f = upper / r;
    return std::max(0.04f, f);
}

uint32_t ring_colour(const Balance& b, int e, int h) {
    const float r = float(e + 9) / float(h + 9);
    const float t = knee(b, h);
    const float lower = b.f(bal::UnterExpVoll), upper = b.f(bal::ObereEXPVoll);
    auto rgb = [](int red, int green, int blue) { return uint32_t(red) << 16 | uint32_t(green) << 8 | uint32_t(blue); };
    const float q = (r - t) / (lower - t);
    if (r <= t || q <= 0.04f) return rgb(128, 128, 128);
    if (r < lower) return rgb(43 + int(177 * q), 221 + int(19 * q), 15 + int(23 * (1 - q)));
    if (r <= upper) {
        const float s = upper > lower ? (r - lower) / (upper - lower) : 0.0f;
        return rgb(220 + int(35 * s), int(240 * (1 - s)), int(15 * (1 - s)));
    }
    return rgb(255, 0, 0);
}

bool creature_engages(const Balance& b, int e, int h) {
    const float r = float(e + 9) / float(h + 9);
    const float t = knee(b, h);
    return r > t && (r - t) / (b.f(bal::UnterExpVoll) - t) > 0.04f;
}

// ---- Der Schlag ------------------------------------------------------------------------------------------

namespace {
// Schadenswürfe eines Wertesatzes (Ende von 0x568D70): je Art ein Wurf, die Stufe nach dem physischen
// Höchstwert; ist jede Art unter 1, wird der physische 15.
PerKind roll_record(Random& r, const CombatBlock& b) {
    PerKind d{};
    bool any = false;
    for (int k = 0; k < kDamageKinds; ++k) {
        d[k] = roll_damage(r, b.damage_min[k], b.damage_max[k], b.damage_max[kPhysical]);
        any = any || d[k] >= 1.0f;
    }
    if (!any) d[kPhysical] = 15.0f;
    return d;
}
}  // namespace

float survival_damage_factor(const Balance& b, int minutes) {
    return (survival_curve(minutes) * b.f(bal::LongivityCombatFactor) + 100.0f) * 0.01f;
}

StrikeResult resolve_strike(const Balance& b, Random& r, const CombatBlock& atk, const CombatBlock& def,
                            const StrikeContext& ctx) {
    StrikeResult res;
    const DifficultyRules dr = difficulty_rules(b, ctx.difficulty);
    float A = atk.attack * ctx.attack_factor * ctx.range_factor;
    float D = def.defense;
    PerKind resist = def.resistance;

    // 4. Verteidiger-NPC unter der Stufe eines Angreifers über Stufe 6.
    if (!ctx.defender_player && def.level < atk.level && atk.level > 6) {
        const float f = std::max(0.04f, level_weighting(b, def.level, atk.level));
        D *= f;
        for (float& v : resist) v *= f < 1.0f ? 2.0f * f : f;
    }
    // 5. Abwehrbewegung: D * 2, Held * 8 und seine Widerstände * 2.
    if (ctx.defender_defending) {
        D *= def.hero ? 8.0f : 2.0f;
        if (def.hero)
            for (float& v : resist) v *= 2.0f;
    }
    // 6. Boss, Champion.
    if (atk.boss)
        A *= b.f(bal::AWFakBoss);
    else if (atk.champion)
        A *= b.f(bal::AWFakChamp);
    if (def.boss)
        D *= b.f(bal::VWFakBoss);
    else if (def.champion)
        D *= b.f(bal::VWFakChamp);
    float fixed_sum = 0;
    for (float v : ctx.fixed_damage) fixed_sum += v;
    const bool fixed = fixed_sum > 0;
    // 7. Schwierigkeit, nur zwischen Spieler und Kreatur. Fixed damage jumps over it (0x56B939 to 0x56C156).
    const bool npc_to_player = !ctx.attacker_player && ctx.defender_player;
    const bool player_to_npc = ctx.attacker_player && !ctx.defender_player;
    if (npc_to_player) A *= dr.proz_aw;
    if (player_to_npc && !fixed) {
        D *= dr.proz_aw;
        for (float& v : resist) v *= dr.proz_res;
    }

    // 8./9. Feste Schäden treffen immer, sonst Trefferwurf. Der Getroffene würfelt in jedem Fall zuerst.
    roll_record(r, def);
    if (fixed) {
        res.hit = true;
        res.chance = 1;
        res.rolled = ctx.fixed_damage;
    } else {
        const PerKind rolled = roll_record(r, atk);
        res.chance = hit_chance(A, D);
        res.hit = roll_hit(r, res.chance) || ctx.no_roll;  // the roll is drawn all the same
        if (!res.hit) return res;
        res.rolled = rolled;
        // Betäubung 862 (0x56D685): gewürfelt, auch wenn der Angreifer die Wirkung nicht hat.
        if (ctx.attacker_weapon) r.below(100);
        if (npc_to_player)
            for (float& v : res.rolled) v *= dr.proz_dmg;
    }
    if (ctx.attacker_player && ctx.survival_minutes > 0)
        for (float& v : res.rolled) v *= survival_damage_factor(b, ctx.survival_minutes);

    // 10./11. Widerstand je Art, Exponent für NPC über dem Verteidiger.
    float exponent = 1.0f;
    if (!ctx.attacker_player && atk.level > def.level) exponent = curve_exponent(level_share(atk.level - def.level));
    const int di = int(ctx.difficulty);
    float total = 0;
    for (int k = 0; k < kDamageKinds; ++k) {
        float d = damage_after_resistance(res.rolled[k], resist[k], exponent);
        d *= b.f(bal::BalanceDmg) * b.f(bal::BalanceRes);
        d *= float(100 - def.damping[size_t(k * kDifficulties + di)]) / 100.0f;
        res.dealt[k] = d;
        total += d;
    }
    // 12. WaffenAll/MagieAll für Kreaturen gegen Spieler, nicht für Boss und Champion.
    if (npc_to_player && !atk.boss && !atk.champion) {
        total *= level_band_factor(b, atk.level, ctx.spell);
    }
    // 14. Grenze für Treffer an Spielern.
    if (ctx.defender_player) {
        const int e = bronze_level(atk.level, dr.off_level_proz, dr.base_off_level);
        total = std::min(total, player_damage_cap(e, ctx.difficulty));
    }
    res.total = total;
    // 15. + 0,5, abgeschnitten.
    // NOLINTNEXTLINE(bugprone-incorrect-roundings): wie die Exe, + 0,5 und abschneiden
    int dmg = static_cast<int>(total + 0.5f);
    // 17. Ereignisfaktor, dann mindestens 1.
    if (ctx.event_factor > 0 && ctx.event_factor < 500 && ctx.event_factor != 1.0f)
        dmg = static_cast<int>(float(dmg) * ctx.event_factor);
    res.damage = std::max(1, dmg);
    return res;
}

// ---- Wirkungen -------------------------------------------------------------------------------------------

float rare_effect_chance(float v, float a, float bb, float c) {
    if (v <= 1.1920929e-7f) return 0;
    const float ch = (1.0f - a / (bb + v)) * 100.0f + 0.5f;
    return std::clamp(ch, 0.0f, c);
}

bool roll_rare_effect(Random& r, float chance) {
    return float(r.below(101)) < chance;
}

float critical_chance(float v) {
    return rare_effect_chance(v, 100, 100, 98);
}

int critical_damage(Random& r, int damage) {
    const int m = r.below(11) + 15;
    return m * damage / 10;
}

PoisonEffect apply_poison(Random& r, float p, float q) {
    PoisonEffect e;
    if (!(p > q)) return e;
    const float through = p - q;
    if (through > 99.0f)
        e.applied = true;
    else
        e.applied = through > float(r.below(100) + 1);
    if (!e.applied) return e;
    e.value = through * 0.1f;
    e.seconds = q > 0 ? p / q : 0;
    return e;
}

int PoisonTicker::tick(float value, float dt) {
    dt = std::min(dt, 0.3f);
    gathered = static_cast<int>(dt * value * 100.0f + float(gathered));
    if (gathered >= 100 && float(gathered) > 99.0f * value) {
        const int dmg = std::max(1, gathered / 100);
        gathered %= 100;
        return dmg;
    }
    return 0;
}

bool knockdown(Random& r, int attacker_level, int own_level, int damage, int health, KnockdownState& s,
               int& new_damage) {
    new_damage = damage;
    const int roll = r.next() & 1;
    if (s.first && s.second) return false;
    if (!(attacker_level - 4 + roll > own_level && damage >= health)) return false;
    // Ein Neuntel bleibt; nähme der Schlag alles, einer weniger (das Leben bleibt mindestens 1).
    int d = health - health / 9;
    if (d >= health) d = health - 1;
    new_damage = std::max(0, d);
    if (!s.first)
        s.first = true;
    else
        s.second = true;
    return true;
}

// ---- Tempo ------------------------------------------------------------------------------------------------

int attack_speed_item_penalty(int speed, int item_level, int hero_level, int skill_level) {
    if (item_level <= hero_level + skill_level) return speed;
    const double q = double(skill_level + hero_level + 9) / double(item_level + 9);
    return std::max(100, static_cast<int>(double(speed) * q * q));
}

float attack_clip_rate(const Balance& b, int attack_speed, float chain, float motion_factor) {
    return float(attack_speed) / 100.0f * chain * b.f(bal::GameSpeed) * motion_factor;
}

// ---- Erfahrung -------------------------------------------------------------------------------------------

float experience_decay(int h) {
    if (h <= 99) return 1.0f;
    if (h <= 124) return static_cast<float>(std::pow(0.985, h - 99));
    if (h <= 149) return static_cast<float>(std::pow(0.98, h - 99));
    return static_cast<float>(std::pow(0.975, h - 109));
}

uint32_t kill_experience(const Balance& b, const KillContext& k) {
    const int e = std::max(1, k.creature_level_bronze), h = std::max(1, k.hero_level);
    const int d = int(k.difficulty);
    float x = float(k.exp_a) + float(e) * float(k.exp_b);
    x *= b.row_f(bal::ProzExp, k.difficulty);
    if (d <= 2) {
        const int cap = b.i(bal::LevelKap, d);
        if (cap > 0 && h > cap) x *= float(cap) * float(cap) / (float(h) * float(h));
    }
    const float base = x;
    x += base * k.bonus_percent / 100.0f;
    if (k.blue_potion) x += 0.5f * base;
    x += 0.07f * float(k.team_members) * base;
    if (k.boss)
        x *= 2.0f;
    else if (k.champion)
        x *= 1.5f;
    x *= level_weighting(b, e, h);
    x *= experience_decay(h);
    if (d <= 3) {
        const int s1 = b.i(bal::StartLevMulti, d + 1), s2 = b.i(bal::StartLevMulti, d + 2);
        if (h > s1 + 10 && s2 - s1 - 9 != 0) x *= std::max(0.0f, float(s2 + 1 - h) / float(s2 - s1 - 9));
    }
    return static_cast<uint32_t>(std::max(1.0f, x));
}

// ---- Kreaturstufen ---------------------------------------------------------------------------------------

int spawn_level(const Balance& b, Random& r, int hero_level, int sector_lo, int sector_hi, Difficulty d) {
    const DifficultyRules dr = difficulty_rules(b, d);
    int level = hero_level;
    if (sector_lo > 0 && sector_hi > 0) {
        const int lo = sector_lo + dr.off_level, hi = sector_hi + dr.level_kap;
        if (level < lo)
            level = lo;
        else if (level <= hi)
            level += r.below(2);
        else
            level = hi;
    }
    level = scale_level(level, dr.off_level_proz, dr.base_off_level);
    if (sector_lo > 0 && sector_hi > 0) level = std::min(level, sector_hi + dr.level_kap);
    return level;
}

int fill_level(const Balance& b, Random& r, int hero_level, int sector_lo, int sector_hi, Difficulty d) {
    const DifficultyRules dr = difficulty_rules(b, d);
    const bool bounded = sector_lo > 0 && sector_hi > 0;
    int level = hero_level;
    if (bounded) {
        const int lo = sector_lo + dr.off_level, hi = sector_hi + dr.level_kap;
        if (level < lo) level = std::min(lo, hi);
    }
    const auto spread = [&r](int n) {
        const int first = r.below(n);
        const int second = r.below(n);
        return (first + second) / 2;
    };
    if (level < 6)
        level += r.below(2);
    else if (level < 30)
        level += spread(4) - 1;
    else if (level < 90)
        level += spread(6) - 2;
    else if (level < 250)
        level += spread(10) - 3;
    level = std::min(scale_level(level, dr.off_level_proz, dr.base_off_level), 300);
    if (bounded) level = std::min(level, sector_hi + dr.level_kap);
    return level;
}

int champion_level(const Balance& b, int opponent_level, int sector_lo, int sector_hi, bool boss, Difficulty d) {
    const DifficultyRules dr = difficulty_rules(b, d);
    const int up = b.i(boss ? bal::LevelUpBoss : bal::LevelUpChamp);
    int level = opponent_level + up;
    if (sector_lo > 0) level = std::max(level, sector_lo + dr.off_level);
    if (sector_hi > 0) level = std::min(level, sector_hi + dr.level_kap + up);
    return scale_level(level, dr.off_level_proz, dr.base_off_level);
}

bool roll_champion(const Balance& b, Random& r) {
    return float(r.below(1001)) < b.f(bal::HarteSau);
}

}  // namespace sacred::rules
