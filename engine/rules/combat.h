#pragma once
// Kampfregeln: Trefferchance, Schaden je Art, Widerstände, Verteidigungshaltung, Boss/Champion, Schwierigkeit,
// Schadensgrenze, kritische Treffer, seltene Wirkungen, Gift, Niederschlag, Angriffstempo, Erfahrung für
// Tötungen, Kreaturstufen beim Erzeugen. Ablauf des Schlags nach OpenSacred docs/re/fight.md "A strike's
// resolution" (0x56B130), Kurve 0x43EEE0 auch nach openheilig engine/combat-formulas.md (Linux-Port, live
// belegt). Herkunft je Formel in docs/module-rules.md.
#include <cstdint>

#include "rules/balance.h"
#include "rules/character.h"
#include "rules/random.h"
#include "rules/types.h"

namespace sacred::rules {

// ---- Grundkurve 0x43EEE0 ----------------------------------------------------------------------------------
// x (1 - 1 / (1 + x / y)^k) mit k = -ln(1 - p) / ln(1 + c); |y| <= 0,001 heißt x / y = 10000; p nur >= 1 wird 0,99
// (so ergeben die Vektoren der Quelle n = 98 und n = 99 unterschiedliche k), c >= -1. share: Anteil w.
float combat_curve(float x, float y, float c, float p, float* share = nullptr);
// Exponent k für einen Angreifer n Stufen über dem Verteidiger (NPC gegen niedrigere): p = (1 + n / 100) / 2.
float level_share(int levels_above);
float curve_exponent(float p, float c = 1.0f);

// Trefferchance A / (A + D) (k = 1). Treffer, wenn (rand() % 1001) * 0,001 < Chance (openheilig "Roll semantics",
// Linux-Port; OpenSacred nennt nur "Wurf 0 bis 1000 durch 1000"; für die Windows-Exe vermutet).
float hit_chance(float attack, float defense);
bool roll_hit(Random& r, float chance);
// Chance im Fenster der Werte in Prozent: floor(min(100, 100 h)).
int hit_chance_percent(float attack, float defense);

// Schaden nach Widerstand: d^2 / (d + r) bei k = 1, allgemein mit dem Exponenten.
float damage_after_resistance(float damage, float resistance, float exponent = 1.0f);

// Schadenswurf zwischen min und max (0x568D70): in Hundertsteln unter 100, Zehnteln unter 1000, Einheiten unter
// 10000, darüber (max - min) r 0,01 + min mit r = 0..100. Negatives max zählt als 1, negatives min als 0.
// Die Stufe wählt der physische Höchstwert (step_max). Ausdruck des Zufalls: lo + rand() % (hi - lo + 1)
// (vermutet, die Quelle nennt ihn nicht).
float roll_damage(Random& r, float min, float max, float step_max);

// Stufenfaktor WaffenAll (MagieAll für Zauber) für Kreaturen gegen Spieler (0x56A890): Band i = erstes von 0..2
// mit AllOverLv[i] <= L <= AllOverLv[i+1], sonst 3; W[i] + (W[i+1] - W[i]) / (L - AllOverLv[i]) (Teilung, keine
// Interpolation, Eigenheit des Originals); <= 0 gibt 1.
float level_band_factor(const Balance& b, int level, bool spell = false);

// Schadensgrenze für Treffer an Spielern (0x56DA04): (6 (E + 9))^1,5 * 0,32258 * m, m = 0,5 .. 1,0 je Schwierigkeit,
// E Angreiferstufe auf Bronze-Maßstab.
float player_damage_cap(int attacker_level_bronze, Difficulty d);

// Fernkampf (0x56B449): Faktor auf A nach Entfernung: 1 bis FernAWMin, linear bis 1 - FernAWProz bei FernAWMax,
// dahinter FernAWProz (Sprung).
float range_attack_factor(const Balance& b, float distance);

// Gewichtung 0x551530 (Erfahrung, Verteidigung, Beute): r = (E + 9) / (H + 9), t = (H + 6) / (H + 9) bis Stufe
// 10, (H - 6) / (H + 9) ab 92, sonst UnterExpAnteil; 0,04 bis t, (r - t) / (UnterExpVoll - t) bis r = 1, 1 bis
// ObereEXPVoll, dann ObereEXPVoll / r, mindestens 0,04.
float level_weighting(const Balance& b, int creature_level_bronze, int hero_level);
// Kampftest (0x542B20): kämpft die Kreatur gegen den Helden?
bool creature_engages(const Balance& b, int creature_level_bronze, int hero_level);

// ---- Der Schlag ------------------------------------------------------------------------------------------
struct StrikeContext {
    Difficulty difficulty = Difficulty::Bronze;
    bool attacker_player = false;   // Kennung <= 16
    bool defender_player = false;
    bool defender_defending = false;  // Abwehrbewegung (Plätze 53..65)
    float event_factor = 1.0f;        // +0x1C: 0,5 bei zwei Waffen oder Faktor der Kunst
    float attack_factor = 1.0f;       // Kunst: A (1,3 + 0,125 L), sonst 1
    float range_factor = 1.0f;        // range_attack_factor bei Fernwaffen
    bool spell = false;               // Zauber: MagieAll statt WaffenAll
    PerKind fixed_damage{};           // feste Schäden (Summe > 0): kein Trefferwurf
};

struct StrikeResult {
    bool hit = false;
    float chance = 0;
    PerKind rolled{};   // gewürfelt, nach ProzDmg
    PerKind dealt{};    // nach Widerstand und Dämpfung
    float total = 0;    // Summe vor Rundung (nach WaffenAll und Grenze)
    int damage = 0;     // abgezogenes Leben
};

// Ablauf 0x56B130 ohne Wirkungen der Items (die liefern critical_*, poison_* usw. einzeln):
// Stufengewichtung der Verteidigung, Abwehrhaltung, Boss/Champion, Schwierigkeit, Trefferwurf, Wurf je Art,
// Widerstand mit Stufenexponent, Dämpfung, BalanceDmg/BalanceRes, WaffenAll, Grenze, + 0,5 abgeschnitten,
// Ereignisfaktor, mindestens 1.
StrikeResult resolve_strike(const Balance& b, Random& r, const CombatBlock& attacker, const CombatBlock& defender,
                            const StrikeContext& ctx);

// ---- Wirkungen -------------------------------------------------------------------------------------------
// Chance seltener Wirkungen (0x5F23A0): (1 - a / (b + v)) 100 + 0,5, 0 bei v <= 2^-23, in 0..c; Wurf rand() % 101.
float rare_effect_chance(float v, float a = 100, float b = 100, float c = 90);
bool roll_rare_effect(Random& r, float chance);
// Kritischer Treffer 859 (100, 100, 98): Schaden floor(m d / 10), m = rand() % 11 + 15.
float critical_chance(float v);
int critical_damage(Random& r, int damage);

// Gift (0x56DFB3, 0x582D50): wirkt, wenn p - q > 99 oder > rand() % 100 + 1 (nur dann gewürfelt).
struct PoisonEffect {
    bool applied = false;
    float value = 0;     // je Sekunde
    float seconds = 0;
};
PoisonEffect apply_poison(Random& r, float poison, float resistance);
// Takt (dt höchstens 0,3 s): gesammelt = floor(dt v 100 + gesammelt); ab 100 und > 99 v fester Schaden
// max(1, floor(gesammelt / 100)), Rest von 100 bleibt.
struct PoisonTicker {
    int gathered = 0;
    int tick(float value, float dt);
};

// Niederschlag (nur Spieler getroffen): fällt, wenn (Angreiferstufe - 4 + (rand() & 1)) > eigene Stufe und
// Schaden >= Leben, außer beide Merker gesetzt; Schaden dann Leben - floor(Leben / 9), höchstens Leben - 1.
struct KnockdownState {
    bool first = false, second = false;
};
bool knockdown(Random& r, int attacker_level, int own_level, int damage, int health, KnockdownState& s,
               int& new_damage);

// ---- Tempo ------------------------------------------------------------------------------------------------
// Angriffstempo bei zu hoher Itemstufe (0x57C6BB): R > v + S: floor(speed ((S + v + 9) / (R + 9))^2), min 100.
int attack_speed_item_penalty(int speed, int item_level, int hero_level, int skill_level);
// Tempo der Angriffsbewegung: Angriffstempo / 100 * Kette * GameSpeed * Eigenfaktor der Bewegung.
float attack_clip_rate(const Balance& b, int attack_speed, float chain = 1.0f, float motion_factor = 1.0f);

// ---- Erfahrung für Tötungen (0x57D860) -------------------------------------------------------------------
struct KillContext {
    int creature_level_bronze = 1;  // E
    int hero_level = 1;             // H
    uint16_t exp_a = 0, exp_b = 0;  // Creature.pak +0x08, +0x0A
    Difficulty difficulty = Difficulty::Bronze;
    bool boss = false, champion = false;
    float bonus_percent = 0;        // 843 in Prozent der Basis
    bool blue_potion = false;       // + 0,5 Basis
    int team_members = 0;           // + 0,07 Basis je Mitglied
};
// Schritte: a + E b; * ProzExp; (LevelKap / H)^2 über LevelKap (nur Bronze bis Gold); Boni; Boss * 2,
// Champion * 1,5; * Gewichtung; * Abklingen über 99; * Ausblenden nach StartLevMulti; mindestens 1.
uint32_t kill_experience(const Balance& b, const KillContext& k);
// Abklingen über Stufe 99 (0x57E050, openheilig sub_8213ED6).
float experience_decay(int hero_level);

// ---- Kreaturstufen beim Erzeugen -------------------------------------------------------------------------
// CreateNPC ohne Marke (0x482510): Heldenstufe in den Grenzen des Sektors (+ OffLevel, + LevelKap), dazwischen
// L + rand() % 2; danach scale_level.
int spawn_level(const Balance& b, Random& r, int hero_level, int sector_lo, int sector_hi, Difficulty d);
// Champion beim Erzeugen: rand() % 1001 < HarteSau (20).
bool roll_champion(const Balance& b, Random& r);

}  // namespace sacred::rules
