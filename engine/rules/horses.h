#pragma once
// Pferde: Preise, Reitprobe, Tempo, Zuschläge des Reiters (docs/module-horses.md). Reine Rechnung auf Balance.bin, ohne
// Spieldaten und ohne Welt. Mit "belegt" markierte Stellen sind an der GOG-Exe 2.28 selbst disassembliert:
//   - Grundpreis 0x426920: Klasse 1 bis 9 floor(a + x (b + c x)) mit x = max(Stufe - 1, 1) und den drei
//   Fließkommawerten
//     je Klasse ab Abbild +0x830 (0xAD4CC0), sonst (5 L + 50) 20.
//   - Verlangter Preis (Fenster 0x6BEB90): P - floor(0,005 s P), s die Handelsfertigkeit (Byte), mindestens P / 2 in
//     einem vorzeichenlosen Vergleich.
//   - Verkauf (Knopf 0x6BE400): floor(0,66 P) auf den verlangten Preis; Heilen: floor(floor(P / most) (most - Leben)
//     0,25), höchstens ein Viertel von P.
//   - Reitprobe 0x4267D0: der Zwerg (Typ 8) nie, sonst genügt Fertigkeit 22 >= w6 der Klasse (ohne Zeile 0).
//   - Angriff 0x57C549: A mal (c(s + 1) + 0,5) 0,01 mit der Kurve (ReitenSkOff, ReitenSKLev, ReitenSKMW) = (67, 30,
//     100) der Fertigkeit 22.
//   - Lebensanteil 0x5527F0, 0x5526C0: 1 + 0,01 curve(w3, Lh, 100, w4) min(1, (Lh + 9) / (Lr + 9)) auf das höchste
//   Leben.
// Was aus OpenSacred docs/re/horses.md übernommen ist, steht in docs/module-horses.md.
#include <cstdint>

#include "gamedata/bin_tables.h"
#include "rules/balance.h"
#include "rules/character.h"
#include "rules/types.h"

namespace sacred::rules {

namespace bal {
// Abbild +0x830 (0xAD4CC0): je Pferdeklasse drei f32 (a, b, c), im Spiel 1000 c, 100, 2.
constexpr uint32_t BasisPferd = 0x830;
// 0xAD578C bis 0xAD5794: Kurve der Reitfertigkeit auf den Angriff (i32 67, 30, 100). HorseOverrideTime 0xAD5704.
constexpr uint32_t ReitenSkOff = 0x12FC, ReitenSKLev = 0x1300, ReitenSKMW = 0x1304, HorseOverrideTime = 0x1274;
}  // namespace bal

constexpr int kSkillRiding = 22;        // Reiten (Text 9399 + 22)
constexpr int kHorseClasses = 9;        // HorseData, Klassen 1 bis 9
constexpr int kHorseCreatureClass = 4;  // Creature.pak +0x04 eines Pferdes (0x4266F0)

// Eine Zeile HorseData (BalanceHorse::values): Tempo, Trampel (größte Zahl je Kreatur, Schaden), Lebenskurve w3, w4,
// Regeneration, nötige Reitfertigkeit.
struct HorseRow {
    int pace = 0, trample_most = 0, trample_damage = 0, health_a = 0, health_b = 0, regeneration = 0, riding = 0;
};

// Pferdeklasse eines Pferdes aus seinem Byte (+0x400): 0 heißt 1 (0x55D260); über 9 gibt es keine Zeile.
int horse_class(int stored);
// Zeile der Klasse, ohne Zeile lauter 0 (die Exe legt dann eine leere Zeile an).
HorseRow horse_row(const BalanceTable& t, int cls);
// Textnummer des Klassennamens: 9069 + Klasse, Klassen über 9 als 9 (0x4267A0).
int horse_class_text(int cls);

// Grundpreis nach Klasse und Stufe (0x426920).
uint32_t horse_base_price(const BalanceTable& t, int cls, int level);
// Verlangter Preis für Held mit Handelsfertigkeit s (nur das untere Byte zählt). Ab Fertigkeit 201 läuft die
// Subtraktion über (vorzeichenloser Vergleich der Exe), das ist mit nachgebaut.
uint32_t horse_asking_price(uint32_t base, int trading_skill);
// Erlös beim Verkauf an den Händler: 0,66 des verlangten Preises.
uint32_t horse_sale_price(uint32_t asking);
// Preis fürs Heilen: price verlangter Preis, most höchstes Leben, shown gezeigtes Leben.
uint32_t horse_heal_price(uint32_t price, uint32_t most, uint32_t shown);

// Darf ein Held des Typs mit Fertigkeit 22 dieses Pferd reiten (0x4267D0)?
bool horse_may_ride(const BalanceTable& t, int hero_type, int skill_riding, int cls);

// Faktor des Angriffs im Sattel (0x57C549): (Kurve(s + 1) + 0,5) / 100 mit s höchstens 255; ohne Fertigkeit 0,675.
float riding_attack_factor(const Balance& b, int skill_riding);

// Anteil am höchsten Leben des Reiters (0x5527F0): 1 + 0,01 Kurve(w3, Stufe des Pferdes, 100, w4) mal
// min(1, (Lh + 9) / (Lr + 9)). Nur für Spielerhelden (Kennung bis 16); dort steht nicht es, sondern der Aufrufer.
float riding_health_factor(const BalanceTable& t, int cls, int horse_level, int rider_level);
// Das höchste Leben mit dem Anteil, auf ganze Zahlen gerundet (0x565D05).
int riding_max_health(const BalanceTable& t, int max_health, int cls, int horse_level, int rider_level);

// Was der Sattel an den Werten des Reiters ändert, sobald er auf einem Pferd sitzt.
struct RiderBonus {
    bool on = false;
    int cls = 1;
    int horse_level = 1;
};
// Legt Reitfaktor und Lebensanteil auf die Kampfwerte des Helden (0x5796A0 nach den Wirkungen): A und der Faktor von A
// mal riding_attack_factor, höchstes Leben mal riding_health_factor. Ohne r.on bleibt alles, wie es ist.
void apply_rider(const Balance& b, const RiderBonus& r, CombatBlock& k);
// Fertigkeit 22 (Grundwert und Gegenstände, höchstens 255) aus den Plätzen der Kampfwerte, 0 ohne.
int riding_skill_of(const CombatBlock& k);

// Darf eine Kunst im Sattel gewirkt werden (0x4D1BE0 für Waffenkünste, 0x4D25A0 für Zauber, an beiden Stellen belegt)?
// Das Flagbyte der Kunst: Bit 1 nicht zu Pferd, Bit 2 zu Pferd nur mit Bogen oder Armbrust (ranged).
bool art_on_horseback(uint8_t flags, bool ranged);

// Tempo des Pferdes in Welteinheiten je Sekunde: Creature.pak Gehen oder Laufen mal GameSpeed mal Tempo w0 der
// Klasse mal 0,01, abgeschnitten (0x4F75F0; das Tempo beider Gangarten ist dasselbe).
int horse_speed(const Balance& b, int creature_speed, int cls);

// Die Kurve 0x565D70: a + 2 (c - a) (1 - 1 / ((x - 1) / b + 1)), unter x < 1 gleich 0.
float horse_curve(float a, float x, float b, float c);

}  // namespace sacred::rules
