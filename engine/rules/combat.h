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

// Trefferchance A / (A + D) (k = 1). Treffer, wenn (rand() % 1001) * 0,001f <= Chance (selbst gelesen:
// 0x56C10A..0x56C12E, fild, fmul float 0,001, fcomp, test ah 0x41; gerechnet in der Genauigkeit des x87).
float hit_chance(float attack, float defense);
bool roll_hit(Random& r, float chance);
// Chance im Fenster der Werte in Prozent: floor(min(100, 100 h)).
int hit_chance_percent(float attack, float defense);

// The defence of a creature as the statistics keep it at its death (0x56AA90 with the factors of a boss or champion).
float creature_defense(const Balance& b, const CombatBlock& creature, Difficulty d);

// Schaden nach Widerstand: d^2 / (d + r) bei k = 1, allgemein mit dem Exponenten.
float damage_after_resistance(float damage, float resistance, float exponent = 1.0f);

// Schadenswurf zwischen min und max (0x568D70): in Hundertsteln unter 100, Zehnteln unter 1000, Einheiten unter
// 10000, darüber (max - min) r 0,01 + min mit r = 0..100. Negatives max zählt als 1, negatives min als 0.
// Die Stufe wählt der physische Höchstwert (step_max). Selbst gelesen (0x569F61..0x56A4BF): die Enden mal 100
// bzw. 10 auf dem x87 abgeschnitten, dann negatives unteres 0, negatives oberes 1; gleiche Enden ohne Wurf, sonst
// lo + rand() % (hi - lo + 1). Ab 10000 ein Wurf rand() % 101 je Art ohne diese Prüfung.
float roll_damage(Random& r, float min, float max, float step_max);

// Stufenfaktor WaffenAll (MagieAll für Zauber) für Kreaturen gegen Spieler (0x56A890), nach der Stufe des
// Angreifers, wie sie ist (+0x3FE, nicht auf Bronze-Maßstab): Band i = erstes von 0..2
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
// Füllfarbe des Lebensrings einer Kreatur nach ihrer Stufe (0x599910, fight.md "The health rings"), 0x00RRGGBB:
// grau, grün bis gelb, gelb bis rot, darüber rot.
uint32_t ring_colour(const Balance& b, int creature_level_bronze, int hero_level);
// Kampftest (0x542B20): kämpft die Kreatur gegen den Helden?
bool creature_engages(const Balance& b, int creature_level_bronze, int hero_level);

// ---- Der Schlag ------------------------------------------------------------------------------------------
struct StrikeContext {
    Difficulty difficulty = Difficulty::Bronze;
    bool attacker_player = false;  // Kennung <= 16
    bool defender_player = false;
    bool defender_defending = false;  // Abwehrbewegung (Plätze 53..65)
    float event_factor = 1.0f;        // +0x1C: 0,5 bei zwei Waffen oder Faktor der Kunst
    float attack_factor = 1.0f;       // Kunst: A (1,3 + 0,125 L), sonst 1
    float range_factor = 1.0f;        // range_attack_factor bei Fernwaffen
    bool attacker_weapon = false;     // Waffe als Gegenstand (Kategorie 5): Wurf der Betäubung 862 nach dem Treffer
    bool spell = false;               // Zauber: MagieAll statt WaffenAll
    bool no_roll = false;             // lands without the roll of a hit (the flyer's blows of 1083, 0x56B130 kind 2)
    int survival_minutes = 0;         // of the player who strikes: more damage (survival_damage_factor)
    uint32_t gold = 0;
    int distance = 0;
    bool periodic = false;   // 0x11: damage ticks cannot leech
    PerKind fixed_damage{};  // feste Schäden (Summe > 0): kein Trefferwurf
};

struct StrikeResult {
    bool stunned = false;
    uint32_t gold_spent = 0;
    bool hit = false;
    float chance = 0;
    PerKind rolled{};  // gewürfelt, nach ProzDmg
    PerKind dealt{};   // nach Widerstand und Dämpfung
    float total = 0;   // Summe vor Rundung (nach WaffenAll und Grenze)
    int damage = 0;    // abgezogenes Leben
};

// Reihenfolge der Würfe wie im Original (selbst gelesen): zuerst die Werte des Getroffenen (0x568D70 bei
// 0x56B6CC), die seinen Schaden mitwürfeln, den niemand liest; dann die des Angreifers (0x56B965) mit seinem
// Schaden, auch wenn er danach verfehlt; dann der Trefferwurf (0x56C10A); nach einem Treffer mit einer Waffe
// rand() % 100 für die Betäubung, auch ohne die Wirkung (0x56D685). Der Niederschlag (knockdown) folgt.
// 0x56B130 includes stun and payment from gold before the damage cap.
// Stufengewichtung der Verteidigung, Abwehrhaltung, Boss/Champion, Schwierigkeit, Trefferwurf, Wurf je Art,
// Widerstand mit Stufenexponent, Dämpfung, BalanceDmg/BalanceRes, WaffenAll, Grenze, + 0,5 abgeschnitten,
// Ereignisfaktor, mindestens 1.
StrikeResult resolve_strike(const Balance& b, Random& r, const CombatBlock& attacker, const CombatBlock& defender,
                            const StrikeContext& ctx);

// What a player's rolled or fixed damage is multiplied with after m minutes in combat stance since his last death:
// 1 + LongivityCombatFactor times the curve of the survival bonus (0x56A50F..0x56A640, 0x56C1B2..0x56C303).
float survival_damage_factor(const Balance& b, int minutes);

// ---- Wirkungen -------------------------------------------------------------------------------------------
// Chance seltener Wirkungen (0x5F23A0): (1 - a / (b + v)) 100 + 0,5, 0 bei v <= 2^-23, in 0..c; Wurf rand() % 101.
float rare_effect_chance(float v, float a = 100, float b = 100, float c = 90);
bool roll_rare_effect(Random& r, float chance);
// Kritischer Treffer 859 (100, 100, 98): Schaden floor(m d / 10), m = rand() % 11 + 15.
float critical_chance(float v);
float item_chance(const Balance& b, int effect, float value);
struct LeechHit {
    int taken, distance;
};
int life_returned(const Balance& b, Difficulty d, float value, LeechHit hit);
int life_spent(const Balance& b, float value, int damage);
int rage_damage(const Balance& b, float value, int damage, float lost);
bool open_wound(Random& r, const CombatBlock& attacker);
bool swooping_type(int type);
int terror_level(const Balance& b, Difficulty d, float value, int level);
int critical_damage(Random& r, int damage);

// Gift (0x56DFB3, 0x582D50): nur bei p > q; wirkt, wenn p - q > 99 oder > rand() % 100 + 1 (nur dann gewürfelt).
struct PoisonEffect {
    bool applied = false;
    float value = 0;  // je Sekunde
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
// The mentor's potion adds this share of the base experience (0x57DC68).
constexpr float kMentorShare = 0.5f;

struct KillContext {
    int creature_level_bronze = 1;  // E
    int hero_level = 1;             // H
    uint16_t exp_a = 0, exp_b = 0;  // Creature.pak +0x08, +0x0A
    Difficulty difficulty = Difficulty::Bronze;
    bool boss = false, champion = false;
    float bonus_percent = 0;   // 843 in Prozent der Basis
    bool blue_potion = false;  // + kMentorShare Basis
    int team_members = 0;      // + 0,07 Basis je Mitglied
};
// Schritte: a + E b; * ProzExp; (LevelKap / H)^2 über LevelKap (nur Bronze bis Gold); Boni; Boss * 2,
// Champion * 1,5; * Gewichtung; * Abklingen über 99; * Ausblenden nach StartLevMulti; mindestens 1.
uint32_t kill_experience(const Balance& b, const KillContext& k);
// Abklingen über Stufe 99 (0x57E050, openheilig sub_8213ED6).
float experience_decay(int hero_level);

// ---- Kreaturstufen beim Erzeugen -------------------------------------------------------------------------
// CreateNPC ohne Marke (0x482510): Heldenstufe in den Grenzen des Sektors (+ OffLevel, + LevelKap), dazwischen
// L + rand() % 2; danach scale_level; der Stufensetzer (0x564D60) hält beim Höchsten des Sektors + LevelKap.
int spawn_level(const Balance& b, Random& r, int hero_level, int sector_lo, int sector_hi, Difficulty d);
// FillSector (0x47C610): Heldenstufe, unter dem Niedrigsten auf dieses gehoben, dann ein Wurf nach dem Band der
// Stufe (unter 6 rand() % 2, unter 30, 90, 250 das Mittel zweier Würfe), scale_level, höchstens 300 und beim
// Höchsten des Sektors gehalten. Im Original gilt die Stufe für alle Kreaturen eines Laufs.
int fill_level(const Balance& b, Random& r, int hero_level, int sector_lo, int sector_hi, Difficulty d);
// Champion oder Boss der Markenstufe 1 beim ersten Schlag oder Umsehen (0x550E50): Gegnerstufe + LevelUpChamp bzw.
// LevelUpBoss, mindestens Sektor-min + OffLevel, höchstens Sektor-max + LevelKap + Zuschlag, dann scale_level.
int champion_level(const Balance& b, int opponent_level, int sector_lo, int sector_hi, bool boss, Difficulty d);
// Champion beim Erzeugen: rand() % 1001 < HarteSau (20).
bool roll_champion(const Balance& b, Random& r);

}  // namespace sacred::rules
