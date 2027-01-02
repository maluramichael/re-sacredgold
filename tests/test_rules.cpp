// Spielregeln (engine/rules, Meilenstein 7 als reine Logik) gegen die Zahlen der Quellen und die Spieldaten
// der GOG 2.28. Herkunft je Fall im Text der Prüfung: "OS" = OpenSacred docs/re/<datei> "<Abschnitt>",
// "OH" = openheilig engine/combat-formulas.md "<Abschnitt>" (Linux-Port, live gemessen). Formeln und belegt/
// vermutet in docs/module-rules.md.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <set>
#include <string>

#include "assets/vfs.h"
#include "check.h"
#include "gamedata/gamedata.h"
#include "model/mdl.h"
#include "rules/arts.h"
#include "rules/balance.h"
#include "rules/character.h"
#include "rules/combat.h"
#include "rules/inventory.h"
#include "rules/item_rules.h"
#include "rules/item_sets.h"
#include "rules/item_sums.h"
#include "rules/loot.h"
#include "rules/random.h"

using namespace sacred;
using namespace sacred::rules;
using sacred::test::check;

namespace {

bool nearby(double a, double b, double eps) {
    return std::fabs(a - b) <= eps;
}

std::string fmt(const char* f, double a) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), f, a);
    return buf;
}

template <typename T>
std::string num(T v) {
    return std::to_string(v);
}

const GameData& data(const std::string& game_dir) {
    static std::unique_ptr<GameData> g;
    static std::string from;
    if (!g || from != game_dir) {
        Vfs vfs(game_dir, "");
        g = std::make_unique<GameData>(GameData::load(vfs));
        from = game_dir;
    }
    return *g;
}

const CreatureRecord& creature(const GameData& g, uint32_t id) {
    const CreatureRecord* c = g.creatures.find(id);
    if (!c) throw std::runtime_error("Kreatur fehlt: " + std::to_string(id));
    return *c;
}

}  // namespace

// ----- Zufall ----------------------------------------------------------------------------------------------

SACRED_TEST(rules_random) {
    // Die Laufzeit-rand() der Exe (0x849B40, in Ghidra gelesen): Startwert 1 gibt die bekannte MSVC-Folge.
    Random r(1);
    const int expect[5] = {41, 18467, 6334, 26500, 19169};
    bool ok = true;
    for (int e : expect) ok = ok && r.next() == e;
    check(ok, "rand(): Startwert 1 gibt 41, 18467, 6334, 26500, 19169 (LCG 0x343FD, 0x269EC3)");
    Random a(77), b(77);
    bool same = true;
    for (int i = 0; i < 1000; ++i) same = same && a.next() == b.next();
    check(same, "gleicher Startwert, gleiche Folge (reproduzierbar)");
    Random c(5);
    bool bounds = true;
    for (int i = 0; i < 2000; ++i) {
        const int v = c.roll(3, 7);
        bounds = bounds && v >= 3 && v <= 7;
    }
    const uint32_t before = c.state();
    const int eq = c.roll(4, 4);
    check(bounds && eq == 4 && c.state() == before && c.roll(-5, -2) >= 0,
          "R(a, b): in den Grenzen, gleiche Grenzen ohne Wurf, negative Grenzen 0/1 (OS items.md)");
}

// ----- Kennungskorrektur (Ghidra) und Balance.bin ----------------------------------------------------------

SACRED_TEST_DATA(rules_inheritance_fix) {
    const GameData& g = data(game_dir);
    const InheritanceStats& s = g.inheritance;
    std::printf("     Kennungskorrektur: %zu Typen 32..713 (0x429950), %zu Weapon.pak-Typen (0x434100)\n",
                s.range_fixes, s.resource_fixes);
    // OpenSacred §6.1 zählt 6: Typ 135 (SERAPHIM_holo, +0x20 = 132) setzt schon 0x4293B0 auf 135
    // (Schreiben nach +0x43A0, in Ghidra gelesen), das hier nicht nachgebaut ist; der Endzustand ist gleich.
    check(s.range_fixes == 7 && g.items[135].resource_id() == 135,
          "0x429950: 7 Typen 32..713 korrigiert (6 nach 0x4293B0, das Typ 135 vorher setzt)");
    check(s.resource_fixes == 116 && s.stamped == 4883 && s.inherited == 2374,
          "0x434100: 116 Weapon.pak-Typen korrigiert, dann Vererbung 2.374 (beide Korrekturen laufen)");
    bool all = true;
    for (uint32_t t = 32; t < 714; ++t)
        if (g.items[t].resource_id() != 0 && g.items[t].resource_id() != t) all = false;
    check(all && g.items[4053].category() == 6, "danach +0x20 in 32..713 leer oder eigener Typ, 4053 Kategorie 6");
}

SACRED_TEST_DATA(rules_balance) {
    const GameData& g = data(game_dir);
    const Balance b(g.balance);
    check(b.f(bal::BalStatOff) == 20 && b.f(bal::BalanceResPh, 0) == 22 && b.f(bal::BalanceResPh, 3) == 25 &&
              b.f(bal::BalCharD, 1) == 440 && b.f(bal::BalCharR, 2) == 320,
          "BalStatOff 20, BalanceResPh 22 .. Gi 25, BalCharFD 440, BalCharMR 320 (OH balance-keymap)");
    const SkillCurve wk = b.curve(bal::WK), hp = b.curve(bal::HP_VW), ko = b.curve(bal::KO);
    check(wk.off == 12 && wk.s == 50 && wk.w == 200 && hp.off == 4 && hp.w == 130 && ko.w == 300,
          "Kurven WK 12/50/200, HP..VW 4/50/130, KO 12/50/300");
    bool rows = true;
    const float aw[5] = {0.65f, 1.0f, 1.5f, 2.5f, 4.5f}, hpr[5] = {1.0f, 1.1f, 1.25f, 1.4f, 1.5f};
    const float res[5] = {1.0f, 2.5f, 5.0f, 7.5f, 15.0f}, exp[5] = {1.0f, 1.35f, 1.77f, 2.26f, 2.83f};
    const int off[5] = {0, 0, 35, 70, 128}, kap[5] = {0, 50, 120, 190, 250}, olp[5] = {0, 9, 14, 19, 25},
              bol[5] = {0, 1, 3, 5, 8};
    for (int d = 0; d < 5; ++d) {
        const DifficultyRules r = difficulty_rules(b, Difficulty(d));
        rows = rows && nearby(r.proz_aw, aw[d], 1e-4) && nearby(r.proz_hp, hpr[d], 1e-4) &&
               nearby(r.proz_res, res[d], 1e-4) && nearby(r.proz_exp, exp[d], 1e-4) && r.off_level == off[d] &&
               r.level_kap == kap[d] && r.off_level_proz == olp[d] && r.base_off_level == bol[d];
    }
    check(rows,
          "Schwierigkeitszeilen ProzAW, ProzHP, ProzRes, ProzExp, OffLevel, LevelKap, OffLevelProz, "
          "BaseOffLevel Bronze bis Niob (OS fight.md \"What the difficulty changes\")");
    check(
        nearby(b.row_f(bal::ProzDmg, Difficulty::Bronze), 0.9, 1e-5) && b.row_f(bal::ProzDmg, Difficulty::Gold) == 1.0f,
        "ProzDmg 0,9 auf Bronze, sonst 1");
    check(b.i(bal::RegInFight) == 36 && b.i(bal::RegEnemyNear) == 48 && b.i(bal::RegNoEnemy) == 128 &&
              b.i(bal::DropSaft) == 180 && b.i(bal::DropGold) == 300 && b.i(bal::DropWaffe) == 330 &&
              b.i(bal::DropRuestung) == 880 && b.f(bal::WurfWarsch) == 350 && b.i(bal::SlotFeasibility) == 250 &&
              b.i(bal::SlotFeasibility2) == 333 && b.f(bal::HarteSau) == 20,
          "Regeneration 36/48/128, Beute 180/300/330/880, WurfWarsch 350, Sockel 250/333, HarteSau 20");
    check(b.f(bal::PriceDmg, 0) == 300 && b.f(bal::PriceDmg, 1) == 10 && nearby(b.f(bal::PriceDmg, 2), 0.4, 1e-6) &&
              b.f(bal::PriceRes, 0) == 450 && b.f(bal::PriceAwVw, 1) == 3 && b.f(bal::PriceAwVw, 4) == 4 &&
              b.f(bal::PriceDFe) == 2 && nearby(b.f(bal::PriceDGi), 1.7, 1e-6) && b.f(bal::PriceRPh) == 2,
          "Preise PriceDmg 300/10/0,4, PriceRes 450, PriceAwVw A 3 D 4, Gewichte (OS items.md \"The worth\")");
    check(b.i(bal::HealingPotion, 0) == 120 && b.i(bal::HealingPotion, 2) == 300 && b.i(bal::PotionDiv, 0) == 1,
          "HealingPotion 120/200/300, PotionDiv Bronze 1");
    check(b.effect_record(811, 3) == 25 && nearby(b.effect_record(811, 4), 2.5, 1e-6),
          "Wirkungssatz 811: r3 25, r4 2,5 (OS items.md, Schwert 7901)");
    std::printf("     StartLevMulti %d %d %d %d %d %d, PotionDiv %d %d %d %d %d, PriceBoni %.0f %.0f %.0f %.0f %.0f\n",
                b.i(bal::StartLevMulti, 0), b.i(bal::StartLevMulti, 1), b.i(bal::StartLevMulti, 2),
                b.i(bal::StartLevMulti, 3), b.i(bal::StartLevMulti, 4), b.i(bal::StartLevMulti, 5),
                b.i(bal::PotionDiv, 0), b.i(bal::PotionDiv, 1), b.i(bal::PotionDiv, 2), b.i(bal::PotionDiv, 3),
                b.i(bal::PotionDiv, 4), b.f(bal::PriceBoni, 0), b.f(bal::PriceBoni, 1), b.f(bal::PriceBoni, 2),
                b.f(bal::PriceBoni, 3), b.f(bal::PriceBoni, 4));
    check(b.i(bal::StartLevMulti, 0) == 20 && b.i(bal::StartLevMulti, 4) == 180,
          "StartLevMulti 20, 60, 100, 140, 180 (OS fight.md, Erfahrung Schritt 9)");
}

// ----- Charakterwerte ---------------------------------------------------------------------------------------

SACRED_TEST(rules_experience) {
    const uint32_t want[10] = {0, 300, 1200, 3000, 5900, 10200, 16400, 24700, 35600, 49500};
    bool ok = true;
    for (int l = 1; l <= 9; ++l) ok = ok && experience_for_level(l) == want[l];
    check(ok, "X(L): 300, 1200, 3000, 5900, 10200, 16400, 24700, 35600, 49500 (OH \"XP thresholds\", live)");
    check(experience_for_level(216) == 2586931600u, "X(216) = 2.586.931.600 (OS fight.md \"The hero's levels\")");
    check(experience_for_level(13) - experience_for_level(12) == 30600,
          "Stufe 13 nach 14: 30.600 (OS fight.md \"A strike's resolution\")");
    check(level_for_experience(0) == 1 && level_for_experience(299) == 1 && level_for_experience(300) == 2 &&
              level_for_experience(5900) == 5 && level_for_experience(4000000000u) == 216,
          "Stufe aus Erfahrung: 0 und 299 Stufe 1, 300 Stufe 2, 5900 Stufe 5, höchstens 216");
    check(experience_to_next_level(1000) == 200 && clamp_experience(5000000000ull) == 2586931599u,
          "bis zur nächsten Stufe, Obergrenze X(216) - 1");
    // Stufenkurve über alle Stufen streng steigend.
    bool rising = true;
    for (int l = 2; l <= 216; ++l) rising = rising && experience_for_level(l) > experience_for_level(l - 1);
    check(rising, "X(L) streng steigend bis 216");
}

SACRED_TEST_DATA(rules_curves) {
    const GameData& g = data(game_dir);
    const Balance b(g.balance);
    check(int(skill_curve(b.curve(bal::WK), 7)) == 52 && int(skill_curve(b.curve(bal::WK), 8)) == 58,
          "Waffenkunde 7 +52 %, 8 +58 % (OS character.md, Fenster Seraphim L14)");
    check(int(skill_curve(b.curve(bal::MK), 5)) == 39 && int(skill_curve(b.curve(bal::MK), 6)) == 46,
          "Magiekunde 5 +39 %, 6 +46 %");
    check(nearby(skill_curve(b.curve(bal::HP_VW), 1), 4.0, 1e-4) &&
              nearby(skill_curve(b.curve(bal::HP_VW), 51), 130, 1e-3) &&
              nearby(skill_curve(b.curve(bal::HP_VW), 50), 128.73, 0.01),
          "HP..VW: Stufe 1 4,00, 51 130,00, 50 128,73 (OH \"The level curve\")");
    check(nearby(skill_curve(b.curve(bal::BK_AW), 50), 198.10, 0.01) &&
              nearby(skill_curve(b.curve(bal::R_Ph), 50), 247.60, 0.01),
          "BK..AW 50: 198,10; R..Ph 50: 247,60 (OH)");
    check(140 + int(skill_curve(b.curve(bal::BK_SP), 1)) == 146 &&
              140 + int(skill_curve(b.curve(bal::BK_SP), 10)) == 174 &&
              std::min(220, 140 + int(skill_curve(b.curve(bal::BK_SP), 60))) == 220,
          "Tempo Gladiator 146 (Fertigkeit 6 auf 1), 174 (10), 220 (60) (OS fight.md \"NPC's attack\")");
    check(nearby(level_factor(20, 1), 29.87, 0.01) && nearby(level_factor(20, 10), 37.72, 0.01) &&
              nearby(level_factor(20, 156), 165, 1e-3),
          "Stufenfaktor F(1) 29,87, F(10) 37,72, F(156) 165 (OS fight.md, OH \"kernel\")");
    check(skills_opened(b, 1, 6) == 2 && skills_opened(b, 6, 50) == 4 && skill_points_for_level(3) == 2,
          "skilllearn 3, 6 bis Stufe 6; ceil(3 / 2) = 2 Fertigkeitspunkte");
    check(grown_attribute(19, 1) == 19 && grown_attribute(8, 1) == 8 && grown_attribute(255, 130) == 3544 &&
              npc_skill_slots(2) == 0 && npc_skill_slots(3) == 1 && npc_skill_slots(36) == 8,
          "Attributwachstum b + floor(b (L - 1) / 10): 255 auf 130 = 3544 (OH); NPC-Plätze 0/1/8");
}

SACRED_TEST_DATA(rules_health) {
    const GameData& g = data(game_dir);
    const Balance b(g.balance);
    check(base_health(22, 22, 22, 22, 1) == 119, "Seraphim Stufe 1: 119 Leben (OS fight.md \"Health\", OH live)");
    check(nearby(health_level_curve(b, 1), 0.766667, 1e-5) && nearby(health_level_curve(b, 2), 0.783333, 1e-5) &&
              nearby(health_level_curve(b, 3), 0.8, 1e-5) && nearby(health_level_curve(b, 60), 1.4, 1e-5) &&
              nearby(health_level_curve(b, 100), 1.6667, 1e-4) && nearby(health_level_curve(b, 216), 2.44, 1e-4),
          "Stufenkurve 0,7667 (1), 0,7833 (2), 0,8 (3), 1,4 (60), 1,67 (100), 2,44 (216), ohne L - s[i]");
    const CombatBlock boss = compute_creature_block(b, creature(g, 577), 3, Difficulty::Bronze, true, false);
    check(boss.max_health == 196,
          "Boss 577 Stufe 3: floor(floor(98 * 2,5) * 0,8) = 196 (OS fight.md \"Health\"): " + num(boss.max_health));
    HealthInput h;
    h.b0 = 22;
    h.b3 = 22;
    h.level = 3;
    h.a0 = grown_attribute(22, 3);
    h.a3 = grown_attribute(22, 3);
    const int l3 = max_health(b, h);
    h.a0 += 2;
    const int l3b = max_health(b, h);
    check(l3 == 155 && l3b == 161,
          "Seraphim Stufe 3: 155, mit zwei Punkten auf a0 161 (OS character.md): " + num(l3) + ", " + num(l3b));
    // Regeneration: gesammelt 170 * 128 / 4096 = 5,31 je Sekunde, gemessen 4,55 (OS fight.md "Health",
    // Seraphim L30): der Sammler behält nur 10 Bits. Takte 0,1 und 0,117 s abwechselnd wie im Original.
    RegenAccumulator acc;
    int gained = 0;
    float secs = 0;
    for (int i = 0; i < 200; ++i) {
        const float dt = (i % 2) ? 0.117f : 0.1f;
        secs += dt;
        gained += acc.tick(170, regeneration_rate(b, RegenSituation::NoEnemy), dt, 50, 500);
    }
    const double per_s = gained / secs;
    check(per_s > 4.3 && per_s < 4.8,
          "Regeneration 170 bei RegNoEnemy: " + fmt("%.2f", per_s) + " je Sekunde (gemessen 4,55, gesammelt 5,31)");
    check(regeneration_value(22) == 44 && regeneration_value(22, 1.0f, Difficulty::Platinum, true) == 33,
          "Regenerationswert 2 a3, feindlich auf Platin floor(1,5 a3)");
    check(death_gold_toll(500, Difficulty::Bronze) == 25 && death_gold_toll(18, Difficulty::Bronze) == 0,
          "Goldverlust Bronze: 500 -> 475, 18 bleibt 18 (OS fight.md \"Health\")");
}

SACRED_TEST_DATA(rules_foe_bonus) {
    const GameData& g = data(game_dir);
    const Balance b(g.balance);
    ItemValues weapon;
    weapon.damage_min[0] = weapon.damage_max[0] = 20;
    weapon.bonus_condition[0] = 5;
    weapon.bonus_effect[0] = 801;
    weapon.bonus_value[0] = 10;
    weapon.bonus_effect[2] = 841;
    weapon.bonus_condition[2] = 5;
    weapon.bonus_value[2] = 50;
    HeroInput input;
    input.equipped = {&weapon};
    const auto equipped = [&] { return compute_hero_block(b, creature(g, 1), input); };
    const CombatBlock hero = equipped();
    check(hero.effects.leech == 0, "A foe condition cannot activate life leech for all opponents");
    StrikeContext ctx;
    ctx.no_roll = true;
    Random r;
    CombatBlock foe;
    foe.creature_class = creature(g, 256).creature_class;
    const auto undead = resolve_strike(b, r, hero, foe, ctx);
    foe.creature_class = creature(g, 313).creature_class;
    const auto bandit = resolve_strike(b, r, hero, foe, ctx);
    check(undead.rolled[0] > bandit.rolled[0], "Only the undead takes the extra weapon damage");
    weapon.bonus_effect[1] = 805;
    weapon.bonus_value[1] = 50;
    for (int cls = 1; cls <= 15; ++cls) {
        if (cls == 13) continue;  // Matches everyone.
        weapon.bonus_condition[0] = weapon.bonus_condition[1] = uint16_t(cls);
        const CombatBlock by = equipped();
        foe.creature_class = cls;
        check(resolve_strike(b, r, by, foe, ctx).rolled[0] == 45, "Flat damage precedes the class percentage");
        foe.creature_class = cls % 12 + 1;
        check(resolve_strike(b, r, by, foe, ctx).rolled[0] == 20, "No bonus carries over to another class");
    }

    weapon.bonus_condition[0] = 0x80;
    weapon.bonus_condition[1] = 0x81;
    foe.ranged = true;
    foe.mounted = true;
    check(resolve_strike(b, r, equipped(), foe, ctx).rolled[0] == 45, "A mounted archer matches both conditions");
    weapon.bonus_condition[0] = 1;
    weapon.bonus_effect[1] = 810;
    weapon.bonus_condition[1] = 5;
    weapon.defense = 20;
    foe.creature_class = 5;
    foe.attack = 30;
    check(resolve_strike(b, r, foe, equipped(), ctx).chance == hit_chance(30, 30),
          "The defender checks the attacker's class");
    CreatureGear gear;
    gear.armed = true;
    gear.items = {&weapon};
    const CombatBlock wolf = compute_creature_block(b, creature(g, 512), 1, Difficulty::Bronze, false, false, gear);
    ctx.defender_player = true;
    const auto bite = resolve_strike(b, r, wolf, hero, ctx);
    check(nearby(bite.rolled[0], 30 * wolf.damage_factor[0] * difficulty_rules(b, ctx.difficulty).proz_dmg, 0.02),
          "A creature's weapon counts class 1 against the hero");
}

SACRED_TEST_DATA(rules_armour_skill) {
    const GameData& g = data(game_dir);
    const Balance b(g.balance);
    ItemValues item;
    item.resist[kPhysical] = 100;
    item.bonus_effect[0] = 847;
    item.bonus_value[0] = 50;
    HeroInput hero;
    hero.skills = {{kSkillArmour, 10}};
    hero.equipped = {&item};
    CreatureRecord npc{};
    npc.skills[0] = kSkillArmour;
    CreatureGear gear;
    gear.items = {&item};
    const auto player = compute_hero_block(b, creature(g, 1), hero);
    constexpr bool kBoss = false, kChampion = false;
    const auto foe = compute_creature_block(b, npc, 30, Difficulty::Bronze, kBoss, kChampion, gear);
    const float expected = 150 + skill_curve(b.curve(bal::R_Ph), 10);
    for (const auto* block : {&player, &foe}) {
        check(nearby(block->resistance[kPhysical], expected, 0.001), "Armour adds to the item's 50 percent");
        check(nearby(block->resistance_factor[kPhysical], expected / 100, 0.001), "Strike factor includes armour");
        check(block->pace == 130 + int(skill_curve(b.curve(bal::R_SP), 10)), "Armour increases pace");
    }
}

SACRED_TEST_DATA(rules_creatures) {
    const GameData& g = data(game_dir);
    const Balance b(g.balance);
    const CombatBlock wolf = compute_creature_block(b, creature(g, 512), 1);
    check(wolf.attack == 13 && nearby(wolf.defense, 16, 1e-4) && nearby(wolf.damage_min[0], 3.33, 0.005) &&
              nearby(wolf.damage_max[0], 4.43, 0.005) && nearby(wolf.resistance[0], 4.48, 0.005),
          "Wolf 512 L1: A 13, D 16, physisch 3,33-4,43, Widerstand 4,48 (OS fight.md \"NPC's attack\")");
    const CombatBlock gob = compute_creature_block(b, creature(g, 76), 1);
    check(nearby(gob.attack, 18.5, 1e-4) && nearby(gob.defense, 20.6, 1e-4) &&
              nearby(gob.damage_min[0], 12.04, 0.005) && nearby(gob.damage_max[0], 21.67, 0.005) &&
              nearby(gob.resistance[0], 6.62, 0.005),
          "Goblinkrieger 76 L1 unbewaffnet: A 18,5, D 20,6, physisch 12,04-21,67, Widerstand 6,62");
    const CombatBlock sk10 = compute_creature_block(b, creature(g, 32), 10);
    const CombatBlock sk40 = compute_creature_block(b, creature(g, 32), 40);
    check(sk10.attack == 47 && sk10.attack_speed == 153 && sk40.attack == 180 && sk40.attack_speed == 182,
          "Skelett 32: L10 A 47 Tempo 153, L40 A 180 Tempo 182 (Faustkampf zählt, Schwertkunde nicht): " +
              num(int(sk10.attack)) + "/" + num(sk10.attack_speed) + ", " + num(int(sk40.attack)) + "/" +
              num(sk40.attack_speed));
    const CombatBlock t200 = compute_creature_block(b, creature(g, 200), 31);
    const CombatBlock t51 = compute_creature_block(b, creature(g, 51), 78);
    check(t200.attack == 142 && t51.defense == 851,
          "Typ 200 L31 A = 100 * 1,43 = 142, Typ 51 L78 D = 200 * 4,26 = 851 (Fertigkeiten addiert): " +
              num(int(t200.attack)) + ", " + num(int(t51.defense)));
    const CombatBlock plat = compute_creature_block(b, creature(g, 76), 1, Difficulty::Platinum);
    check(plat.attack_speed == 170 && plat.pace == 160, "Platin: feindliche Kreaturen Tempo 170, Gang 160");
}

SACRED_TEST_DATA(rules_heroes) {
    const GameData& g = data(game_dir);
    const Balance b(g.balance);
    size_t ok_base = 0;
    for (const HeroTemplate& t : g.heroes) {
        const CharacterSheet s = sheet_from_template(t, creature(g, t.stats.hero_class));
        bool same = s.level == 1 && s.experience == 0 && s.gold == 5000;
        for (int i = 0; i < kAttributes; ++i) same = same && s.stats.base[i] == int(t.stats.base_attributes[i]);
        ok_base += same ? 1 : 0;
        const CombatBlock k = compute_hero_block(b, creature(g, t.stats.hero_class), hero_input(s));
        std::string skills;
        for (const SkillSlot& sk : s.skills) skills += " " + num(sk.id) + ":" + num(sk.level);
        std::printf(
            "     Klasse %u: A %.2f D %.2f phys %.2f-%.2f Wid %.2f %.2f %.2f %.2f Leben %d Tempo %d Gang %d,"
            " Fertigkeiten%s, %zu Items angelegt\n",
            t.stats.hero_class, k.attack, k.defense, k.damage_min[0], k.damage_max[0], k.resistance[0], k.resistance[1],
            k.resistance[2], k.resistance[3], k.max_health, k.attack_speed, k.pace, skills.c_str(), s.equipped.size());
    }
    check(ok_base == 8, "8 Vorlagen: Stufe 1, 5.000 Gold, Grundwerte = Creature.pak der Klasse");
    const HeroTemplate& sera_t = g.heroes[1];
    const CharacterSheet sera = sheet_from_template(sera_t, creature(g, 1));
    const CombatBlock s = compute_hero_block(b, creature(g, 1), hero_input(sera));
    check(nearby(s.attack, 28.5, 1e-4) && nearby(s.defense, 26.4, 1e-4),
          "Seraphim Start: A 28,50, D 26,40 (OS character.md \"In opensacred-game\")");
    check(nearby(s.resistance[0], 2.24, 0.005) && nearby(s.resistance[1], 1.77, 0.005) &&
              nearby(s.resistance[2], 1.52, 0.005) && nearby(s.resistance[3], 1.75, 0.005),
          "Seraphim Widerstände 2,24 / 1,77 / 1,52 / 1,75");
    check(nearby(s.damage_min[0], 29.79, 0.005) && nearby(s.damage_max[0], 32.63, 0.005),
          "Seraphim physisch 29,79-32,63 (Klinge 21-23 * (1 + 0,2987 + Waffenkunde 0,12))");
    check(s.max_health == 119 && s.attack_speed == 154 && s.pace == 132,
          "Seraphim Leben 119, Angriffstempo 154 (140 + 811 14), Gang 132 (130 + 812 2)");
    // Gladiator (Hero00): Schwert 22/28 + 801 von 11 * a0 33 / 100.
    const CharacterSheet glad = sheet_from_template(g.heroes[0], creature(g, 2));
    const CombatBlock gl = compute_hero_block(b, creature(g, 2), hero_input(glad));
    check(nearby(gl.attack, 28.5, 1e-4) && nearby(gl.defense, 22.6, 1e-4) && nearby(gl.damage_min[0], 40.19, 0.01) &&
              nearby(gl.damage_max[0], 49.60, 0.01),
          "Gladiator Start: A 28,50, D 22,60, physisch 40,19-49,60 (OS character.md)");
    check(nearby(gl.resistance[0], 2.41, 0.005) && nearby(gl.resistance[1], 1.41, 0.005) && gl.resistance[2] == 0 &&
              nearby(gl.resistance[3], 1.46, 0.005),
          "Gladiator Widerstände 2,41 / 1,41 / 0 / 1,46");
    // Seraphim Stufe 5, je ein Punkt auf a1 und a3: Faktoren 1,2299 / 1,2299 / 1,2012 / 1,2476.
    StatInput st;
    st.level = 5;
    for (int i = 0; i < kAttributes; ++i) st.base[i] = creature(g, 1).base[i];
    st.spent[kEndurance] = 1;
    st.spent[kPhysRegen] = 1;
    const auto a = attributes_of(st);
    const PerKind r1 = resistances(b, st, a);
    const float raw0 = float(a[kPhysRegen] + a[kEndurance]) / 22.0f;
    check(nearby(r1[0] / raw0, 1.2299, 1e-4),
          "Seraphim L5: Widerstandsfaktor 1,2299 (OS character.md): " + fmt("%.4f", r1[0] / raw0));
    // Kampfkunst der Vorlagen: gespeicherte Regenerationszeit = berechnete (Fertigkeit 25 verkürzt).
    size_t art_ok = 0, art_n = 0;
    for (const HeroTemplate& t : g.heroes) {
        std::vector<std::pair<int, int>> skills;
        for (int i = 0; i < 8; ++i)
            if (t.stats.skills[i])
                skills.push_back({t.stats.skills[i], t.stats.skill_base[i] + t.stats.skill_bonus[i]});
        for (const HeroArt& art : t.stats.arts) {
            const WeaponArtRecord* w = known_weapon_art(art.id);
            const SpellRecord* sp = known_spell(art.id);
            if (!w && !sp) continue;
            const float base = w ? weapon_art_regeneration(*w, art.level) : spell_regeneration(*sp, art.level);
            const float t2 = shortened_regeneration(b, base, art.id, skills);
            ++art_n;
            if (nearby(t2, art.regeneration, 0.01))
                ++art_ok;
            else
                std::printf("     Kunst %u Stufe %u: gespeichert %.2f, gerechnet %.2f\n", art.id, art.level,
                            art.regeneration, t2);
        }
    }
    check(art_n >= 5 && art_ok == art_n, "Kunstzeiten der Vorlagen gleich der Rechnung: " + num(art_ok) + " von " +
                                             num(art_n) + " (1071 15,0, 18 24,0, 1059 13,39, 1057 7,14 ...)");
}

// ----- Kampf -----------------------------------------------------------------------------------------------

SACRED_TEST_DATA(rules_hit_and_damage) {
    const GameData& g = data(game_dir);
    const Balance b(g.balance);
    check(nearby(hit_chance(12.02f, 26.4f), 0.313, 0.0005) && nearby(hit_chance(19.5f, 26.4f), 0.424837, 1e-5),
          "Trefferchance A / (A + D): 0,313 (OS Goblin gegen Seraphim), 0,424837 (OH live 19,5/26,4)");
    check(nearby(hit_chance(14.3f, 24.4f), 0.370, 0.0005) && nearby(hit_chance(14.3f, 195.2f), 0.068, 0.0005) &&
              hit_chance_percent(28.5f, 14.0f) == 67,
          "Abwehrhaltung D 24,4 -> 195,2: 0,370 -> 0,068 (OS fight.md \"The hero's defence\"); Fenster in %");
    check(nearby(damage_after_resistance(19.466999f, 2.2414f), 17.457, 0.001) &&
              nearby(damage_after_resistance(23.291998f, 2.241398f), 21.247356, 1e-4) &&
              nearby(damage_after_resistance(21.824999f, 2.241398f), 19.792351, 1e-4),
          "Schaden d^2 / (d + r): 19,467 -> 17,457 (OS), 23,292 -> 21,247356 (OH live)");
    const float k2 = curve_exponent(0.75f);
    check(nearby(k2, 2.0, 1e-5) && nearby(damage_after_resistance(21.185999f, 2.241398f, k2), 20.992071, 1e-4) &&
              nearby(damage_after_resistance(23.210999f, 2.241398f, k2), 23.030998, 1e-4),
          "Exponent k = 2 (Anteil 0,75): 21,186 -> 20,992071, 23,211 -> 23,030998 (OH live)");
    check(nearby(curve_exponent(level_share(99)), 7.64, 0.01) && nearby(curve_exponent(level_share(98)), 6.64, 0.01) &&
              nearby(curve_exponent(level_share(100)), 6.64, 0.01) && nearby(curve_exponent(level_share(0)), 1.0, 1e-6),
          "Stufenexponent: n = 99 7,64, n = 98 und >= 100 6,64, n = 0 1 (OS fight.md, Orakel)");
    const float w[9] = {0.65f, 0.625f, 0.6125f, 0.75f, 0.6667f, 0.85f, 0.76f, 0.95f, 0.855f};
    const int lv[9] = {1, 2, 4, 5, 10, 11, 20, 21, 40};
    bool band = true;
    for (int i = 0; i < 9; ++i) band = band && nearby(level_band_factor(b, lv[i]), w[i], 1e-3);
    check(
        band && std::isinf(level_band_factor(b, 0)),
        "WaffenAll-Faktor (Teilung): 0,65 / 0,625 / 0,6125 / 0,75 / 0,667 / 0,85 / 0,76 / 0,95 / 0,855, L0 unendlich");
    check(std::lround(player_damage_cap(1, Difficulty::Bronze)) == 75 &&
              std::lround(player_damage_cap(1, Difficulty::Niobium)) == 150 &&
              nearby(player_damage_cap(60, Difficulty::Bronze), 1358, 1.0),
          "Schadensgrenze: 75 (L1 Bronze), 150 (L1 Niob), etwa 1.358 (L60) (OS fight.md)");
    check(nearby(level_weighting(b, 5, 20), 0.04, 1e-6) && nearby(level_weighting(b, 18, 20), 0.54023, 1e-4) &&
              nearby(level_weighting(b, 80, 92), 0.2, 1e-4) && nearby(level_weighting(b, 2, 2), 1.0, 1e-6),
          "Gewichtung: Goblin L5 gegen L20 0,04, L18 0,54023, L80 gegen L92 0,2 (OS fight.md)");
    check(nearby(range_attack_factor(b, 100), 1.0, 1e-6) && nearby(range_attack_factor(b, 1000), 0.75, 1e-5) &&
              nearby(range_attack_factor(b, 1001), 0.25, 1e-6),
          "Fernkampf: 1 bis 250, 0,75 bei 1000, dahinter 0,25 (Sprung)");
    Random r(9);
    check(
        nearby(roll_damage(r, 21.635f, 21.635f, 21.635f), 21.63, 1e-4) && nearby(roll_damage(r, -3, -2, 5), 0.0, 1.01),
        "Schadenswurf in Hundertsteln, negative Grenzen 0/1");
    // Ganzer Schlag: Goblin L1 mit festem Wurf 21,63 (Ende 21,635f: die Exe schneidet 100 * Ende ab) gegen die
    // Seraphim (Widerstand 2,2414) auf Bronze:
    // 21,63 * 0,9 = 19,467 -> 17,457 -> * 0,65 = 11,35 -> 11 Leben (OS fight.md "A strike's resolution").
    CombatBlock atk;
    atk.level = 1;
    atk.attack = 12.02f;
    atk.damage_min = {21.635f, 0, 0, 0};
    atk.damage_max = {21.635f, 0, 0, 0};
    CombatBlock def;
    def.level = 1;
    def.hero = true;
    def.defense = 26.4f;
    def.resistance = {2.2414f, 1.77f, 1.52f, 1.75f};
    StrikeContext ctx;
    ctx.defender_player = true;
    Random rr(2026);
    int hits = 0, right = 0;
    for (int i = 0; i < 4000; ++i) {
        const StrikeResult s = resolve_strike(b, rr, atk, def, ctx);
        if (!s.hit) continue;
        ++hits;
        if (s.damage == 11 && nearby(s.rolled[0], 19.467, 0.001)) ++right;
    }
    const double rate = double(hits) / 4000.0;
    check(right == hits && nearby(rate, hit_chance(12.02f * 0.65f, 26.4f), 0.02),
          "Schlag Goblin -> Seraphim: jeder Treffer 11 Leben, Trefferquote " + fmt("%.3f", rate) +
              " (A * ProzAW 0,65 auf Bronze)");
}

SACRED_TEST(rules_effects) {
    check(nearby(rare_effect_chance(10, 300, 301, 75), 4.04, 0.01), "Betäubung 862 (300, 301, 75): Wert 10 -> 4,04 %");
    check(nearby(critical_chance(100), 50.5, 1e-4) && rare_effect_chance(1e9f, 100, 100, 98) == 98,
          "Kritisch 859: 100 v / (100 + v) + 0,5, höchstens 98");
    Random r(3);
    int lo = 1000, hi = 0;
    for (int i = 0; i < 2000; ++i) {
        const int d = critical_damage(r, 100);
        lo = std::min(lo, d);
        hi = std::max(hi, d);
    }
    check(lo == 150 && hi == 250, "kritischer Schaden * 1,5 .. 2,5 (rand() % 11 + 15)");
    PoisonTicker pt;
    int total = 0, ticks = 0;
    for (int i = 0; i < 100; ++i) {
        const int d = pt.tick(8.0f, 0.1f);
        if (d) {
            total += d;
            ++ticks;
        }
    }
    check(ticks >= 8 && ticks <= 11 && total >= 70 && total <= 85,
          "Gift v = 8: Treffer von etwa 8 je Sekunde (OS fight.md \"The poison\"): " + num(ticks) + " Treffer, " +
              num(total));
    KnockdownState ks;
    int health = 17, dmg = 0;
    Random kr(1);
    bool f1 = knockdown(kr, 15, 1, 30, health, ks, dmg);
    health -= dmg;
    bool f2 = knockdown(kr, 15, 1, 30, health, ks, dmg);
    health -= dmg;
    bool f3 = knockdown(kr, 15, 1, 30, health, ks, dmg);
    check(f1 && f2 && !f3 && health == 1,
          "Niederschlag: L1 bei 17 Leben, Goblin L15: fällt auf 1, noch einmal, "
          "der dritte Treffer tötet (OS fight.md \"A knock-down\")");
    check(int(140 * weapon_speed_share(8, 1, 0)) == 48 && weapon_speed_share(5, 10, 0) == 1,
          "Itemstufe über Held: 140 (10/17)^2 = 48 (Stab 3809, OS fight.md)");
}

SACRED_TEST_DATA(rules_kill_experience) {
    const GameData& g = data(game_dir);
    const Balance b(g.balance);
    KillContext k;
    k.exp_a = 9;
    k.exp_b = 18;
    k.creature_level_bronze = 2;
    k.hero_level = 2;
    const uint32_t x1 = kill_experience(b, k);
    k.blue_potion = true;
    const uint32_t x2 = kill_experience(b, k);
    k.blue_potion = false;
    k.creature_level_bronze = 4;
    k.hero_level = 1;
    const uint32_t x3 = kill_experience(b, k);
    k.hero_level = 2;
    const uint32_t x4 = kill_experience(b, k);
    k.creature_level_bronze = 1;
    k.hero_level = 1;
    const uint32_t x5 = kill_experience(b, k);
    check(x1 == 45 && x2 == 67 && x3 == 68 && x4 == 75 && x5 == 27,
          "Erfahrung Goblin (9 + 18 L): L2 an L2 45, blauer Trank 67, L4 an L1 68, an L2 75, L1 an L1 27 "
          "(OS fight.md): " +
              num(x1) + " " + num(x2) + " " + num(x3) + " " + num(x4) + " " + num(x5));
    check(experience_decay(99) == 1.0f && nearby(experience_decay(100), 0.985, 1e-6) &&
              nearby(experience_decay(150), std::pow(0.975, 41), 1e-6),
          "Abklingen über 99: 0,985^(H - 99), ab 150 0,975^(H - 109) (OH \"Award-side\")");
    k.creature_level_bronze = 10;
    k.hero_level = 10;
    k.boss = true;
    const uint32_t xb = kill_experience(b, k);
    check(xb == 2u * (9u + 180u), "Boss * 2");
    check(survival_bonus(14) == 0 && survival_bonus(15) == 1 && survival_bonus(121) == 5,
          "Überlebensbonus: 0 unter 15 min, 1 ab 15, 5 ab 121 (OS spawning.md)");
    // 0x56A50F..0x56A640: half of the curve (LongivityCombatFactor 0.5), 13 / 133 of 100 % after 14 minutes.
    check(survival_damage_factor(b, 1) == 1.0f && std::fabs(survival_damage_factor(b, 14) - 1.04887f) < 1e-4f,
          "survival bonus on the damage: none in the first minute, 4.9 % after 14");
    check(scale_level(10, 9, 1) == 12 && bronze_level(12, 9, 1) == 10 && bronze_level(1, 9, 1) == 1,
          "Stufe hoch floor(L (1 + P/100) + B + 0,5) und zurück");
    Random r(11);
    bool band = true;
    std::set<int> seen;
    for (int i = 0; i < 200; ++i) {
        band = band && spawn_level(b, r, 3, 10, 20, Difficulty::Bronze) == 10 &&
               spawn_level(b, r, 90, 10, 20, Difficulty::Bronze) == 20;
        seen.insert(spawn_level(b, r, 15, 10, 20, Difficulty::Bronze));
    }
    check(band && seen == std::set<int>{15, 16},
          "Spawnstufe im Band (10, 20): Held 3 -> 10, 90 -> 20, 15 -> 15 oder 16 (OH \"CLAMP\")");
    Random rc(5);
    int champs = 0;
    for (int i = 0; i < 100000; ++i) champs += roll_champion(b, rc) ? 1 : 0;
    check(champs > 1700 && champs < 2300, "Champion rand() % 1001 < 20: " + num(champs) + " von 100.000 (2 %)");
    check(creature_engages(b, 10, 10) && !creature_engages(b, 1, 30),
          "Kampftest: gleich stark ja, viel schwächer nein");
}

// ----- Erster Kampf (S9): Würfe und Stufen wie in der Exe --------------------------------------------------

SACRED_TEST_DATA(rules_strike_alchemy) {
    const LootTables tables(data(game_dir));
    DropContext kill;
    kill.creature_type = 76;
    int potions = 0;
    for (uint32_t seed = 1; seed <= 64; ++seed) {
        Random normal(seed), enchanted(seed);
        normal.roll(0, 1000);
        const auto drops = roll_drops(tables, normal, kill);
        const bool healing = normal.below(100) < 25;
        kill.alchemy = 10000;
        const auto extra = kill_drops(tables, enchanted, kill);
        if (!healing) {
            check(extra.size() == drops.size(), "868 misses do not add a drop");
            check(normal.state() == enchanted.state(), "868 misses consume only the usual kill roll");
            continue;
        }
        check(extra.size() == drops.size() + 1 && extra.back().type == 5171, "868 adds a bronze healing potion last");
        roll_potion(normal, kill.difficulty);
        check(normal.state() == enchanted.state(), "868 keeps the ordinary potion draws before forcing row five");
        ++potions;
    }
    check(potions > 0 && potions < 64, "868 covers hits and misses");
}

SACRED_TEST_DATA(rules_strike_items) {
    const GameData& g = data(game_dir);
    const Balance b(g.balance);
    const auto bronze = Difficulty::Bronze;
    ItemValues item;
    std::vector<SkillSlot> skills;
    const auto effect = [&](uint32_t id) {
        item.bonus_effect[0] = id;
        item.bonus_value[0] = 50;
        return sum_items({&item}, 1, {}, skills).effects;
    };
    check(life_returned(b, bronze, effect(841).leech, {80, 1300}) == 20 &&
              life_returned(b, Difficulty::Niobium, 50, {80, 1300}) == 10,
          "841 distance and difficulty");
    check(life_spent(b, effect(842).sacrifice, 101) == 49, "842 truncates twice with the float 0.01");
    check(terror_level(b, bronze, effect(852).terror, 40) == 30, "852 includes the base at the hero's level");
    check(effect(853).sight == 50 && effect(865).light == 50, "853 map sight and 865 light radius are independent");
    check(swooping_type(35) && !swooping_type(512) && Random(1).below(101) < effect(855).cage,
          "855 applies to a flight lizard, not a wolf");
    check(Random(6).below(100) < item_chance(b, 861, 10000) && effect(861).stonewall == 50,
          "861 stonewall uses the balance curve");
    check(Random(6).below(100) < item_chance(b, 863, 10000) && effect(863).exorcism == 50,
          "863 exorcism precedes the rise roll");
    check(rage_damage(b, effect(867).rage, 100, 0.5f) == 125, "867 half life lost adds a quarter");
    check(effect(868).alchemy == 0, "868 does not set the marker");
    item.bonus_effect[1] = 841;
    check(effect(868).alchemy == 50 && item_chance(b, 868, 10000) == 25, "868 with a marker caps at 25");
    CombatBlock by, to;
    by.effects.stun = effect(862).stun * 100;
    to.effects.gold_shield = effect(866).gold_shield;
    StrikeContext ctx;
    ctx.no_roll = ctx.attacker_weapon = true;
    ctx.gold = 5;
    Random r(6), order(6);
    const StrikeResult hit = resolve_strike(b, r, by, to, ctx);
    order.next();
    order.next();
    order.next();
    check(hit.stunned && hit.gold_spent == 5 && r.state() == order.state(),
          "hit 58, then 862 rolls 73 of 100, then 866 rolls 21 of 101");
    const SetSums sets = set_sums({{31, 5}, {60, 3}, {40, 2}, {48, 4}}, bronze);
    by.wound_ten = sets.wound_ten;
    by.wound_six = sets.wound_six;
    Random wound(115), two(115);
    two.next();
    two.next();
    check(by.wound_ten == 10 && by.wound_six == 6 && open_wound(wound, by) && wound.state() == two.state(),
          "31/60 includes 10 and 40/48 still draws once");
    check(set_sums({{61, 4}}, bronze).fireball_chance == 0 && set_sums({{61, 4}}, bronze, {61}).fireball_chance == 15,
          "61 requires all three sockets");
}

SACRED_TEST_DATA(rules_strike_order) {
    const GameData& g = data(game_dir);
    const Balance b(g.balance);
    // Trefferwurf: (rand() % 1001) * 0,001f <= Chance (0x56C12E). Bei 512 ist das Produkt als float genau.
    uint32_t seed = 1;
    while (Random(seed).below(1001) != 512) ++seed;
    Random a(seed), c(seed);
    check(roll_hit(a, 512.0f * 0.001f) && !roll_hit(c, std::nextafter(512.0f * 0.001f, 0.0f)),
          "Treffer bei Wurf = Chance, daneben knapp darunter");
    // Enden doppelt genau abgeschnitten, gleiche Enden ohne Wurf (0x569F6D).
    Random r(5);
    const float v = roll_damage(r, 3.33f, 3.33f, 3.33f);
    check(nearby(v, 3.32, 1e-5) && r.state() == Random(5).state(),
          "3,33f * 100 abgeschnitten ist 332, gleiche Enden ziehen nichts: " + fmt("%.4f", v));
    // Reihenfolge: Schaden des Getroffenen, Schaden des Angreifers, Trefferwurf, bei Treffer mit Waffe noch einer.
    CombatBlock atk, def;
    atk.level = def.level = 1;
    atk.attack = 20;
    def.defense = 20;
    atk.damage_min = {10, 0, 0, 0};
    atk.damage_max = {20, 0, 0, 0};
    def.damage_min = {30, 5, 0, 0};
    def.damage_max = {40, 8, 0, 0};
    def.hero = true;
    StrikeContext ctx;
    ctx.defender_player = true;
    ctx.attacker_weapon = true;
    bool same = true;
    int hits = 0, misses = 0;
    for (uint32_t s = 1; s <= 200; ++s) {
        Random engine(s), by_hand(s);
        const StrikeResult res = resolve_strike(b, engine, atk, def, ctx);
        by_hand.range(3000, 4000);
        by_hand.range(500, 800);
        const int rolled = by_hand.range(1000, 2000);
        const bool hit = roll_hit(by_hand, res.chance);
        if (hit) by_hand.below(100);
        same = same && hit == res.hit && engine.state() == by_hand.state() &&
               (!hit || nearby(res.rolled[0], double(rolled) * 0.01 * 0.9, 1e-3));
        (hit ? hits : misses)++;
    }
    check(same && hits > 20 && misses > 20,
          "Reihenfolge der Würfe des Schlags (0x56B6CC, 0x56B965, 0x56C10A, 0x56D685)");
    // WaffenAll nach der Stufe, wie sie ist: auf Silber Stufe 6 -> 0,70 (Bronze-Maßstab 5 gäbe 0,75).
    CombatBlock npc, hero;
    npc.level = hero.level = 6;
    StrikeContext fx;
    fx.difficulty = Difficulty::Silver;
    fx.defender_player = true;
    fx.fixed_damage = {100, 0, 0, 0};
    Random fr(1);
    const StrikeResult w = resolve_strike(b, fr, npc, hero, fx);
    const double expect =
        100.0 * double(b.f(bal::BalanceDmg)) * double(b.f(bal::BalanceRes)) * double(level_band_factor(b, 6));
    check(nearby(w.total, expect, 0.05), "WaffenAll mit der Stufe 6 auf Silber: " + fmt("%.2f", w.total));
    // Gift nur bei p > q gewürfelt (0x56DFCF).
    Random pr(3);
    const PoisonEffect none = apply_poison(pr, 5, 10);
    check(!none.applied && pr.state() == Random(3).state(), "Gift unter dem Widerstand zieht keinen Zufall");
}

SACRED_TEST_DATA(rules_difficulty_resistance) {
    const GameData& g = data(game_dir);
    const Balance b(g.balance);
    CombatBlock hero, creature;
    hero.level = creature.level = 6;  // no weighting by level
    hero.attack = 20;
    hero.damage_min = hero.damage_max = {100, 100, 100, 100};
    creature.resistance = {50, 40, 30, 20};
    for (int d = 0; d < kDifficulties; ++d) {
        StrikeContext weapon;
        weapon.difficulty = Difficulty(d);
        weapon.attacker_player = true;
        weapon.no_roll = true;
        StrikeContext spell = weapon;
        spell.spell = true;
        spell.fixed_damage = {100, 100, 100, 100};
        Random r(1);
        const StrikeResult by_spell = resolve_strike(b, r, hero, creature, spell);
        const StrikeResult by_weapon = resolve_strike(b, r, hero, creature, weapon);
        const float proz_res = difficulty_rules(b, weapon.difficulty).proz_res;
        const float balance = b.f(bal::BalanceDmg) * b.f(bal::BalanceRes);
        bool spell_right = true, weapon_right = true;
        for (size_t k = 0; k < size_t(kDamageKinds); ++k) {
            const float resist = creature.resistance[k];
            spell_right =
                spell_right && nearby(by_spell.dealt[k], damage_after_resistance(100, resist, 1) * balance, 1e-3);
            weapon_right = weapon_right && nearby(by_weapon.dealt[k],
                                                  damage_after_resistance(100, resist * proz_res, 1) * balance, 1e-3);
        }
        check(spell_right, "difficulty " + num(d) + ": the resistance to a spell stays as it is (0x56B939), total " +
                               fmt("%.2f", by_spell.total));
        check(weapon_right, "difficulty " + num(d) + ": the resistance to a weapon times ProzRes " +
                                fmt("%.2f", proz_res) + " (0x56BC3A), total " + fmt("%.2f", by_weapon.total));
    }
}

SACRED_TEST_DATA(rules_first_levels) {
    const GameData& g = data(game_dir);
    const Balance b(g.balance);
    Random r(17);
    std::set<int> npc_top, fill_start, fill_far, fill_top;
    for (int i = 0; i < 400; ++i) {
        npc_top.insert(spawn_level(b, r, 4, 1, 4, Difficulty::Bronze));
        fill_start.insert(fill_level(b, r, 1, 1, 4, Difficulty::Bronze));
        fill_far.insert(fill_level(b, r, 1, 25, 38, Difficulty::Bronze));
        fill_top.insert(fill_level(b, r, 60, 1, 4, Difficulty::Bronze));
    }
    check(npc_top == std::set<int>{4}, "CreateNPC: Held auf dem Höchsten des Sektors gibt nie mehr");
    check(
        fill_start == std::set<int>{1, 2} && fill_far == std::set<int>{24, 25, 26, 27} && fill_top == std::set<int>{4},
        "FillSector: Band 1..4 gibt 1 oder 2, Band 25..38 mit Held 1 gibt 24..27, über dem Band das Höchste");
    check(champion_level(b, 1, 1, 4, false, Difficulty::Bronze) == 3 &&
              champion_level(b, 20, 1, 4, false, Difficulty::Bronze) == 6 &&
              champion_level(b, 1, 25, 38, true, Difficulty::Bronze) == 25,
          "Champion: Gegner + 2, im Band des Sektors (Höchstes + 2)");
    // Itemstufe: "mindestens 1" mit zweitem Wurf; bei Stufe 1 und Schlüssel 17 kommt darum auch 0 vor.
    Random l(2);
    int zeros = 0;
    for (int i = 0; i < 4000; ++i) zeros += drop_item_level(l, 17, 1, 0, 0) == 0 ? 1 : 0;
    check(zeros > 800 && zeros < 1200,
          "Schlüssel 17 auf Stufe 1: Stufe 0 in etwa einem von vier Fällen: " + num(zeros));
    // Typwahl nach der Stufe der Kreatur: eine Kreatur der Stufe 1 lässt nichts mit Mindeststufe über 1 fallen.
    const LootTables t(g);
    DropContext c;
    c.creature_type = 76;
    c.creature_level = 1;
    c.exp_b = 18;
    Random d(7);
    int items = 0, above = 0;
    for (int i = 0; i < 20000; ++i)
        for (const DropItem& it : roll_drops(t, d, c)) {
            // Uniques and set pieces (keys 0 and 1) go by their required level, not by the level of the template.
            if (it.kind != DropItem::Item || it.type == 1712 || it.quality_key < 2) continue;
            ++items;
            for (const LootCandidate& k : t.candidates(it.category))
                if (k.type == it.type && k.min_level > 1) ++above;
        }
    check(items > 500 && above == 0,
          "Beute einer Kreatur der Stufe 1: Mindeststufe höchstens 1 (" + num(items) + " Teile)");
    // Typwahl 0x5C7FA0 (Karte 3684): keine Setteile; mit dem Helden am Rechner kommt öfter etwas, das er führen kann;
    // das Zittern reicht über 3 hinaus, also auch Stücke mit Satzstufe 15 bis 20 auf Stufe 12.
    const SetIndex sets(g.sets);
    RequirementInput who;
    who.hero_class = kSeraphim;
    who.level = 12;
    const auto record = [&g](uint32_t type) { return g.weapons.find(type); };
    int set_pieces = 0, plain = 0, with_hero = 0, beyond = 0;
    Random one(11), two(11);
    for (int i = 0; i < 4000; ++i) {
        for (const bool hero : {false, true}) {
            const uint32_t type = choose_item_type(t, hero ? two : one, cat::Weapon, 12, 16, 0, hero ? &who : nullptr);
            const WeaponRecord* w = type ? record(type) : nullptr;
            if (!w) continue;
            if (sets.set_of(type)) ++set_pieces;
            if (std::max(w->values.level, w->values.required_level) >= 15) ++beyond;
            if (class_may_wield(kSeraphim, w->weapon_kind, type) &&
                check_requirements(w->values, who) == RequirementResult::Ok)
                ++(hero ? with_hero : plain);
        }
    }
    check(set_pieces == 0, "keine Setteile in der Beute: " + num(set_pieces));
    check(with_hero > plain + 200, "öfter tragbar: " + num(with_hero) + " statt " + num(plain));
    check(beyond > 0, "Satzstufe über Stufe + 3 kommt vor: " + num(beyond));
}

// ----- Gegenstände -----------------------------------------------------------------------------------------

SACRED_TEST_DATA(rules_items) {
    const GameData& g = data(game_dir);
    const Balance b(g.balance);
    const WeaponRecord* blade = g.weapons.find(7901);
    check(blade && item_footprint(7901, 5, blade).width == 1 && item_footprint(7901, 5, blade).height == 3 &&
              item_footprint(4007, 0, nullptr).width == 2 && item_footprint(1, cat::Helmet, nullptr).height == 2 &&
              item_footprint(1, cat::Belt, nullptr).height == 1,
          "Größe: 7901 1 x 3 aus Weapon.pak, 4007 2 x 2, Helm 2 x 2, Gürtel 2 x 1 (OS inventory.md)");
    const uint32_t w7901 = item_worth(b, blade->values, cat::Weapon);
    check(w7901 == 1120 && blade->values.price == 1120,
          "Wert 7901: 713 -> 738 -> 747, Faktor 1,5 durch 811 -> 1.120 = Satzpreis (OS items.md \"The worth\"): " +
              num(w7901));
    // Statistik: berechneter Wert = Satzpreis, berechnete Stufe = Satzstufe über alle Weapon.pak-Sätze.
    size_t priced = 0, price_eq = 0, levels = 0, level_eq = 0, req_eq = 0;
    for (const WeaponRecord& w : g.weapons.records()) {
        const uint32_t t = w.id();
        if (t >= g.items.size()) continue;
        const int category = g.items[t].category();
        if (category == cat::Potion || category == cat::Book || category == cat::Rune || w.values.price == 0) continue;
        bool special = false;
        for (uint32_t e : w.values.bonus_effect)
            if ((e & 0xFFFF) >= 840 && (e & 0xFFFF) <= 867) special = true;
        if (!special) {
            ++priced;
            if (item_worth(b, w.values, category) == w.values.price) ++price_eq;
        }
        const WeaponModTemplate* tm = find_template_for_item(g.wpmod, g.weapons, t);
        if (tm && tm->words[6] > 0) {
            ++levels;
            const int lvl = estimate_item_level(w.values, int(tm->words[6]));
            if (lvl == w.values.level) ++level_eq;
            if (required_level_for(lvl) == w.values.required_level) ++req_eq;
        }
    }
    std::printf("     Wert = Satzpreis: %zu von %zu; Stufe = Satzstufe: %zu, verlangte Stufe: %zu von %zu\n", price_eq,
                priced, level_eq, req_eq, levels);
    check(priced > 1000 && price_eq * 10 >= priced * 8,
          "Wertformel trifft den Satzpreis bei mindestens 80 % der Sätze ohne Sonderwirkung: " + num(price_eq) +
              " von " + num(priced));
    // Die Stufen in Weapon.pak sind nicht die der Formel: der Client rechnet sie beim Laden neu (OS items.md
    // "The level an item asks"), die Datei hält ältere Werte. Daher nur der Beleg der Quelle (Stab 3809).
    const WeaponRecord* staff = g.weapons.find(3809);
    const WeaponModTemplate* stm = find_template_for_item(g.wpmod, g.weapons, 3809);
    const int staff_level = staff && stm ? estimate_item_level(staff->values, int(stm->words[6])) : -1;
    check(staff_level == 8 && stm && stm->words[6] == 113,
          "Stab 3809: T 50, S 113 -> 100 * 50 / 113 = 44,25 -> 7,7 -> Stufe 8 (OS items.md): " + num(staff_level));
    check(estimate_item_level(ItemValues{}, 0) == 1 && required_level_for(8) == 5 && required_level_for(30) == 22,
          "verlangte Stufe floor((L + 9) 0,8 - 8,5): Stab 3809 Stufe 8 -> 5, Schwert Stufe 30 -> 22 (OS items.md)");
    // Handel: Seraphim L1, Charisma 17, ohne Handel (OS inventory.md §9, trade.md).
    check(sell_price(b, 400, 0, 17, 1) == 125 && sell_price(b, 1120, 0, 17, 1) == 200 &&
              sell_price(b, 600, 0, 17, 1) == 155 && sell_price(b, 6, 0, 17, 1) == 2 && buy_price(400, 0) == 585,
          "Verkauf: Trank 400 -> 125, 7901 1120 -> 200, Schriftrolle 600 -> 155, Rune 6 -> 2; Kauf Trank 585");
    // Anforderungen.
    RequirementInput ri;
    ri.hero_class = kSeraphim;
    ri.level = 1;
    check(check_requirements(blade->values, ri) == RequirementResult::Ok, "7901 passt zur Seraphim auf Stufe 1");
    ItemValues need;
    need.required_level = 5;
    ItemValues mage_only;
    mage_only.flags = hero_class_bit(kMage);
    check(check_requirements(need, ri) == RequirementResult::Level &&
              check_requirements(mage_only, ri) == RequirementResult::WrongClass,
          "Anforderungen: Stufe 5 zu hoch, Magier-Item falsche Klasse");
    // Gold: L1 17..23, L10 165..231 (OS items.md "A pass").
    Random r(42);
    int lo1 = 1 << 30, hi1 = 0, lo10 = 1 << 30, hi10 = 0;
    for (int i = 0; i < 5000; ++i) {
        const int a = gold_amount(b, r, 1), c = gold_amount(b, r, 10);
        lo1 = std::min(lo1, a);
        hi1 = std::max(hi1, a);
        lo10 = std::min(lo10, c);
        hi10 = std::max(hi10, c);
    }
    check(lo1 == 17 && hi1 == 23 && lo10 == 165 && hi10 == 231, "Gold L1 17-23, L10 165-231");
    // Tränke.
    check(healing_percent(b, PotionSize::Small, Difficulty::Bronze) == 100 &&
              drink_healing(b, PotionSize::Small, Difficulty::Bronze, 40, 119) == 119 && belt_kind(5171) == 1 &&
              healing_potion_size(5140) == int(PotionSize::Large),
          "Heiltrank auf Bronze: 40 von 119 -> 119 (OS items.md), Gürtelart rot");
    check(drink_healing(b, PotionSize::Small, Difficulty::Bronze, 20, 174) == 174,
          "kleiner Heiltrank füllt auf Stufe 4 von 20 auf 174 (im laufenden Original gesehen, Karte 3608)");
    bool used = true;
    drink_healing(b, PotionSize::Small, Difficulty::Bronze, 119, 119, &used);
    check(!used, "bei vollem Leben wird kein Trank verbraucht");
    // Sockel: 25 % einen, davon 33 % einen zweiten.
    Random rs(7);
    int with = 0, two = 0;
    for (int i = 0; i < 40000; ++i) {
        const auto k = roll_sockets(b, rs, 3, cat::Weapon, Difficulty::Bronze);
        with += k.empty() ? 0 : 1;
        two += k.size() >= 2 ? 1 : 0;
    }
    check(nearby(double(with) / 40000, 0.25, 0.01) && nearby(double(two) / with, 0.333, 0.02),
          "Sockel: " + fmt("%.3f", double(with) / 40000) + " mit Sockel (250 Promille), zweiter " +
              fmt("%.3f", double(two) / with) + " (333 Promille)");
    check(family_max_sockets(b, 0) == 3 && family_max_sockets(b, 4) == 4 && family_max_sockets(b, 14) == 0,
          "höchste Sockelzahl je Familie: Schwert 3, Zweihänder 4, Ring 0 (Balance.bin Tabelle 1)");
}

SACRED_TEST_DATA(rules_equipment_inventory) {
    const GameData& g = data(game_dir);
    check(class_has_slot(kSeraphim, kWings) && !class_has_slot(kSeraphim, kGloves) &&
              !class_has_slot(kSeraphim, kGreaves) && class_has_slot(kDwarf, kCannon) &&
              !class_has_slot(kDwarf, kArms) && class_has_slot(kMage, kRing4) && !class_has_slot(kMage, kShoulder) &&
              !class_has_slot(kGladiator, kRing3),
          "Plätze je Klasse (OS inventory.md §4): Seraphim Flügel ohne Handschuhe und Beinschienen, Zwerg Kanone");
    std::array<uint32_t, kEquipSlots> worn{};
    worn[kRing1] = 1;
    check(first_free_slot(kMage, worn, cat::Ring, 2, 0) == kRing2 && slot_accepts(kLeftHand, cat::Shield, 1200, 0) &&
              slot_accepts(kLeftHand, 0, 5633, 0) && !slot_accepts(kRightHand, cat::Weapon, 1, 12),
          "erster freier Ring, Schild und Fackel links, Armbrust (12) nicht rechts");
    check(two_handed(7, 1) && !two_handed(1, 1) && weapon_hands(5, 1) == 3 && !class_may_wield(kDwarf, 7, 1) &&
              !class_may_wield(kSeraphim, 3, 1) && class_may_wield(kGladiator, 3, 1),
          "Zweihänder, Hände, Klassengrenzen der Waffen (OS inventory.md)");
    // Raster: die Vorlage legt drei Tränke und die Fackel spaltenweise ab (Index 0, 20, 40, 60).
    const HeroContainer& bp = g.heroes[1].backpack;
    InventoryGrid grid(bp.width(), bp.height());
    bool same = true;
    uint32_t obj = 100;
    for (const BackpackCell& c : bp.cells) {
        int x = -1, y = -1;
        const bool ok = grid.add(++obj, {c.width ? c.width : uint8_t(1), c.height ? c.height : uint8_t(1)}, &x, &y);
        same = same && ok && grid.index_of(x, y) == int(c.index);
    }
    check(same && bp.cells.size() == 4,
          "Rucksack 20 x 8: spaltenweises Ablegen ergibt die Zellen der Vorlage "
          "(0, 20, 40, 60)");
    InventoryGrid full(InventoryGrid::kBackpackWidth, InventoryGrid::kBackpackHeight);
    int placed = 0;
    while (full.add(uint32_t(1000 + placed), {1, 3})) ++placed;
    check(placed == 40 && full.free_cells() == 40, "20 x 8 nimmt 40 Schwerter (1 x 3), 40 Zellen bleiben frei");
    check(full.remove(1000) && full.fits(0, 0, {1, 3}) && !full.fits(19, 6, {1, 3}),
          "Entfernen gibt Zellen frei, Rand wird geprüft");
    const SetIndex sets(g.sets);
    int with_set = 0;
    for (const ItemSet& s : g.sets.sets)
        if (s.used && s.items[0] && sets.set_of(s.items[0]) == s.number) ++with_set;
    std::array<uint32_t, 19> wearing{};
    const ItemSet& s2 = g.sets.sets[2];
    for (int i = 0; i < 3 && i < s2.piece_count; ++i) wearing[size_t(i)] = s2.items[i];
    const auto counts = sets.count_worn(wearing);
    const auto it = counts.find(2);
    check(with_set == 65 && it != counts.end() && it->second == std::min(3, int(s2.piece_count)) &&
              active_set_bonuses(2, 3).size() == 2 && set_bonus_value(set_bonus_rows(2)[0], Difficulty::Niobium) == 23,
          "Sets: 65 Sets aus sets.bin, getragene Teile gezählt, Set 2 ab 3 Teilen floor(10 D), Niob 23");
}

SACRED_TEST_DATA(rules_loot) {
    const GameData& g = data(game_dir);
    const Balance b(g.balance);
    const LootTables lt(g);
    std::printf("     Kandidaten der Typwahl: %zu (Waffen %zu, Rüstungen %zu, Ringe %zu)\n", lt.candidate_count(),
                lt.candidates(cat::Weapon).size(), lt.candidates(cat::Armour).size(), lt.candidates(cat::Ring).size());
    check(lt.candidates(cat::Weapon).size() > 100 && lt.candidates(cat::Ring).size() > 5, "Kandidatenlisten gefüllt");
    // Dolch 1712 (Vorlage S 50, w 10) auf Stufe 1 Bronze: nur physisch 12-15 in 84,6 % (OS items.md "a goblin's
    // dagger").
    Random r(1234);
    int phys_only = 0, n = 4000, lo = 99, hi = 0, made = 0, a_lo = 99, a_hi = 0;
    for (int i = 0; i < n; ++i) {
        const MadeItem m = make_item(lt, r, 1712, 1, Difficulty::Bronze, 0);
        if (!m.made) continue;
        ++made;
        const ItemValues& v = m.values;
        const bool only = v.damage_max[1] == 0 && v.damage_max[2] == 0 && v.damage_max[3] == 0;
        if (only) {
            ++phys_only;
            lo = std::min<int>(lo, v.damage_min[0]);
            hi = std::max<int>(hi, v.damage_max[0]);
        }
        if (v.attack) {
            a_lo = std::min<int>(a_lo, v.attack);
            a_hi = std::max<int>(a_hi, v.attack);
        }
    }
    std::printf("     Dolch 1712 L1: %d von %d nur physisch (%d-%d), A %d-%d\n", phys_only, made, lo, hi, a_lo, a_hi);
    check(made == n && lo == 12 && hi == 15 && nearby(double(phys_only) / made, 0.846, 0.03),
          "Dolch 1712 L1 Bronze: nur physisch 12-15 in etwa 84,6 %");
    check(a_lo >= 5 && a_hi <= 21 && a_hi > a_lo, "Dolch 1712: A in 5-21 (OS items.md)");
    const DamageSplit l4 = [&] {
        Random q(5);
        for (;;) {
            const MadeItem m = make_item(lt, q, 1712, 4, Difficulty::Bronze, 14);
            if (m.values.damage_max[1] == 0 && m.values.damage_max[2] == 0 && m.values.damage_max[3] == 0) {
                DamageSplit d;
                d.min[0] = m.values.damage_min[0];
                d.max[0] = m.values.damage_max[0];
                return d;
            }
        }
    }();
    check(l4.min[0] == 16 && l4.max[0] == 19, "Dolch 1712 L4: 16-19");
    // Qualitätsschlüssel ohne Bonus, Gewichtung 1 (Summen 70, 160, .. 1620, 4620): OpenSacred nennt 0,7 % für
    // Schlüssel 0 und 30 % für 16 als Anteile der Gewichte. u = 1 + rand() % 10000 ist aber schief (rand() reicht
    // bis 32767, 0..2767 kommen viermal vor): erwartet 276/32768 = 0,84 %, 10149/32768 = 30,97 %, Rest 49,26 %.
    Random rq(99);
    std::map<int, int> keys;
    for (int i = 0; i < 200000; ++i) ++keys[roll_quality_key(b, rq, 0, 1.0f)];
    check(nearby(keys[16] / 200000.0, 0.3097, 0.005) && nearby(keys[0] / 200000.0, 0.0084, 0.0012) && keys[2] == 0 &&
              nearby(keys[17] / 200000.0, 0.4926, 0.005),
          "Qualitätsschlüssel: 16 " + fmt("%.4f", keys[16] / 200000.0) + ", 0 " + fmt("%.4f", keys[0] / 200000.0) +
              ", 17 " + fmt("%.4f", keys[17] / 200000.0) + " (Gewichte 7, 9, 0, 3 .. 300, 544, Wurf rand() % 10000)");
    Random rl(3);
    bool hi_ok = true;
    for (int i = 0; i < 300; ++i) {
        hi_ok = hi_ok && drop_item_level(rl, 5, 10, 0, 0) == 10;
        const int v30 = drop_item_level(rl, 5, 30, 0, 0), v50 = drop_item_level(rl, 5, 50, 0, 0);
        hi_ok = hi_ok && v30 >= 30 && v30 <= 31 && v50 >= 50 && v50 <= 52;
    }
    check(hi_ok, "Itemstufe hi = floor(1,05 lo + 0,5): 10 bei 10, 31 bei 30, 52 bei 50");
    // Beutemischung einer gewöhnlichen Kreatur (Klasse 2, L10 gegen Held L10).
    DropContext c;
    c.creature_type = 76;
    c.creature_class = 2;
    c.creature_level = 10;
    c.hero_level = 10;
    c.exp_b = 0;
    c.player_kill = false;
    c.art_levels = 100000;  // praktisch keine Runen: die Mischung der Quelle zählt ohne sie (rules_runes)
    Random rd(2024);
    std::map<int, int> kinds;
    int items = 0, weapons = 0, armour = 0, jewels = 0;
    const int kills = 40000;
    for (int i = 0; i < kills; ++i)
        for (const DropItem& d : roll_drops(lt, rd, c)) {
            ++kinds[int(d.kind)];
            ++items;
            if (d.kind == DropItem::Item) {
                if (d.rolled_category == cat::Weapon)
                    ++weapons;
                else if (d.rolled_category == cat::Ring || d.rolled_category == cat::Amulet)
                    ++jewels;
                else
                    ++armour;
            }
        }
    const double per = double(items) / kills;
    std::printf("     Beute je Kreatur %.3f; Tränke %.3f, Gold %.3f, Waffen %.3f, Rüstung %.3f, Schmuck %.3f\n", per,
                double(kinds[DropItem::Potion]) / items, double(kinds[DropItem::Gold]) / items, double(weapons) / items,
                double(armour) / items, double(jewels) / items);
    check(nearby(per, 0.35, 0.01), "Beute je gewöhnlicher Kreatur 0,35 (WurfWarsch 350 Promille)");
    check(nearby(double(kinds[DropItem::Potion]) / items, 0.18, 0.01) &&
              nearby(double(kinds[DropItem::Gold]) / items, 0.246, 0.01) &&
              nearby(double(weapons) / items, 0.19, 0.01) && nearby(double(armour) / items, 0.34, 0.015) &&
              nearby(double(jewels) / items, 0.05, 0.01),
          "Mischung 18 % Tränke, 25 % Gold, 19 % Waffen, 34 % Rüstung, 5 % Schmuck (OS items.md \"What it makes\")");
    c.boss = true;
    Random rb(77);
    int boss_items = 0;
    for (int i = 0; i < 5000; ++i) boss_items += int(roll_drops(lt, rb, c).size());
    check(double(boss_items) / 5000 > 1.5,
          "Boss: mehr Würfe (N + R(1, 4), P * 2): " + fmt("%.2f", double(boss_items) / 5000));
}

SACRED_TEST_DATA(rules_runes) {
    const GameData& g = data(game_dir);
    const Balance b(g.balance);
    const LootTables lt(g);
    check(b.f(bal::UpgradeDrop) == 50.0f && b.f(bal::RuneInventoryFactor) == 3.0f && b.f(bal::RunesPerBoss) == 1.5f &&
              b.f(bal::RuneChanceFactorMax) == 2.0f,
          "Balance: UpgradeDrop 50, RuneInventoryFactor 3, RunesPerBoss 1,5, RuneChanceFactorMax 2");
    DropContext c;
    c.creature_type = 76;
    c.creature_class = 2;
    c.hero_class = kSeraphim;
    const float most = rune_factor(b, c);
    c.champion = true;
    check(most == 2.0f && rune_factor(b, c) == 3.0f, "ohne Runen und Künste r = 2, Champion 3 (0x5598B0)");
    c.champion = false;
    c.hero_level = c.creature_level = 10;
    c.art_levels = 20;
    c.runes_carried = 6;  // Nenner 6 / 3 + 20 = 22
    const double x = double(b.f(bal::RunenProLevel, 1)) * 10.0 / 22.0;
    const double want =
        std::min(2.0, std::max(0.01, x > 1 ? x * x * x * x * x : x * x * x * x * level_weighting(b, 10, 10)));
    check(nearby(rune_factor(b, c), want, 1e-4), "x = Stufe * RunenProLevel der Seraphim / (Runen / 3 + Stufen)");
    // Am Boden sichtbar: jeder Runentyp hat sein Modell in models.pak.
    const Vfs vfs(game_dir, "");
    const ModelPak models(vfs.require("PAK/models.pak"));
    int unseen = 0;
    for (const uint32_t type : rune_types())
        if (type >= g.items.size() || g.items[type].category() != cat::Rune || models.find(g.items[type].name()) < 0)
            ++unseen;
    check(rune_types().size() == 123 && unseen == 0,
          "123 Runentypen (0x9565A0) der Kategorie 28 mit Modell (" + num(unseen) + " ohne)");
    // Anteil, Typen und Gedächtnis: bei r = 2 eine Rune in 100 von 1000 Durchgängen, die keinen Trank geben.
    c = DropContext();
    c.creature_type = 76;
    c.creature_class = 2;
    c.player_kill = false;
    Random r(31);
    int items = 0, runes = 0, wrong = 0;
    for (int i = 0; i < 40000; ++i)
        for (const DropItem& d : roll_drops(lt, r, c)) {
            ++items;
            if (d.kind != DropItem::Rune) continue;
            ++runes;
            if (d.category != cat::Rune || d.values.type != d.type || g.items[d.type].rune() == 0) ++wrong;
        }
    const double share = double(runes) / items;
    check(nearby(share, 0.082, 0.008) && wrong == 0, "Runen: " + fmt("%.3f", share) + " der Beute (erwartet 0,082)");
    c.boss = true;
    c.creature_id = 5;
    DropMemory memory;
    c.memory = &memory;
    int most_runes = 0, most_jewels = 0, total = 0;
    for (int i = 0; i < 3000; ++i) {
        c.creature_id = uint32_t(100 + i);
        int n = 0, j = 0;
        for (const DropItem& d : roll_drops(lt, r, c)) {
            n += d.kind == DropItem::Rune ? 1 : 0;
            j += d.rolled_category == cat::Ring || d.rolled_category == cat::Amulet ? 1 : 0;
        }
        most_runes = std::max(most_runes, n);
        most_jewels = std::max(most_jewels, j);
        total += n;
    }
    check(most_runes == 1 && most_jewels == 1 && total > 300,
          "je Kreatur höchstens eine Rune und ein Schmuck (0xAD3FFC, 0xAD4000)");
    c.memory = nullptr;
    c.creature_class = 6;
    int animal = 0;
    for (int i = 0; i < 3000; ++i)
        for (const DropItem& d : roll_drops(lt, r, c)) animal += d.kind == DropItem::Rune ? 1 : 0;
    c.creature_class = 2;
    c.creature_type = 592;
    for (int i = 0; i < 3000; ++i)
        for (const DropItem& d : roll_drops(lt, r, c)) animal += d.kind == DropItem::Rune ? 1 : 0;
    check(animal == 0, "Tiere (Klasse 6) und die Typen 516, 592, 593 lassen keine Rune fallen");
    // Goldhaufen: jeder Wurf fällt vor der Stufenprüfung.
    Random p(9), q(9);
    check(gold_pile_type(p, 1) == 5132 && q.next() >= 0 && p.state() == q.state(),
          "Goldhaufen auf Stufe 1: ein Wurf rand() % 13 (0x55A764)");
}

SACRED_TEST_DATA(rules_arts) {
    const GameData& g = data(game_dir);
    const Balance b(g.balance);
    const WeaponArtRecord* a1071 = known_weapon_art(1071);
    const WeaponArtRecord* a1059 = known_weapon_art(1059);
    const WeaponArtRecord* a1057 = known_weapon_art(1057);
    check(a1071 && weapon_art_regeneration(*a1071, 1) == 15 && weapon_art_regeneration(*a1071, 3) == 25,
          "1071: 10 + 5 L, 15 s auf 1, 25 s auf 3 (OS arts.md)");
    const std::vector<std::pair<int, int>> glad = {{25, 1}};
    check(nearby(shortened_regeneration(b, weapon_art_regeneration(*a1059, 1), 1059, glad), 13.39, 0.01) &&
              nearby(shortened_regeneration(b, weapon_art_regeneration(*a1057, 1), 1057, glad), 7.14, 0.01) &&
              nearby(shortened_regeneration(b, weapon_art_regeneration(*a1057, 2), 1057, glad), 9.82, 0.01),
          "Gladiator mit Fertigkeit 25 auf 1 (1,12): 1059 13,39, 1057 7,14, auf 2 9,82");
    check(nearby(15.0f / art_regen_speed(22), 12.3, 0.01), "Anzeige 1071: 15 / 1,22 = 12,3 s (Tooltip)");
    check(nearby(28.5f * weapon_art_attack_factor(1), 40.61, 0.01) &&
              nearby(28.5f * weapon_art_attack_factor(3), 47.74, 0.01) &&
              art_percent(weapon_art_damage_factor(*a1071, 1)) == -19 && art_percent(1.3f + 0.125f * 1) == 42,
          "Kunst im Schlag: A 28,5 (1,3 + 0,125 L) = 40,61 / 47,74, Schaden -19 %, Angriff +42 %");
    const SpellRecord* s18 = known_spell(18);
    check(s18 && spell_regeneration(*s18, 1) == 24 && spell_value(*s18, 0, 1) == 15 && spell_value(*s18, 0, 20) == 30,
          "Zauber 18: 15 + 9 L = 24 s, Wert 0 14 + L bis 30");
    check(combo_time({15, 8}) == 24 && nearby(combo_speed({22, 22}), 1.22, 1e-6) &&
              nearby(combo_time({14, 33, 32}) / combo_speed({37, 37, 37}), 58.4, 0.05),
          "Kombo 1071 + 1070: 24 s, Tempo 1,22; Stufe 8: (1 + 79) / 1,37 = 58,4 s");
    check(npc_art_level(b, 13, false, false) == 3 && npc_art_level(b, 13, true, false) == 4 &&
              npc_art_level(b, 13, false, true) == 3,
          "NPC-Kunststufe floor(L / 5) + 1, Boss * 1,4, Champion * 1,2");
    std::vector<ArtSlot> arts = {{1071, 1, 0, 15, 0, 1}, {1070, 1, 0, 8, 0, 1}, {18, 1, 0, 24, 0, 1}};
    use_art(arts, 0);
    check(arts[0].remaining == 15 && arts[1].remaining == 8 && arts[2].remaining == 0,
          "Benutzen addiert die Zeit zu allen Waffenkünsten (je an ihrer Zeit gehalten), nicht zu Zaubern");
    for (int i = 0; i < 100; ++i) tick_arts(arts, 1.0f, art_regen_speed(22), 0.1f);
    check(arts[1].ready() && !arts[0].ready() && nearby(arts[0].remaining, 15 - 12.2, 0.01),
          "Takt: Rest -= Faktor Tempo dt (1,22 / s)");
}
