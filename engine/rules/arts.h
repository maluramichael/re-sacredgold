#pragma once
// Kampfkünste und Zauber als Daten und Formeln (ohne Darstellung). Nach OpenSacred docs/re/arts.md: zwei
// Tabellen in der Exe (Zauber 0x952A38, Sätze zu 0x94 Byte; Waffenkünste 0x94FDB0, 0x78 Byte), Regeneration
// 0x4D25C0/0x4D1C00/0x571080, Verkürzung durch Fertigkeiten 0x565DC0, Benutzen 0x562470, Takt 0x562730.
// Die Tabellen stehen nicht in den Spieldaten, sondern in der Exe; ihre Zahlen für die Helden liegen in
// rules/art_tables.inc (docs/module-rules.md "Kampfkünste").
#include <cstdint>
#include <vector>

#include "rules/balance.h"
#include "rules/types.h"

namespace sacred::rules {

// Zauber (Tabelle 1): Regeneration in ganzen Sekunden L [+0x40] + [+0x3E].
// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding): Felder in der Reihenfolge der Tabelle der Exe, wenige
// hundert Stück
struct SpellRecord {
    uint16_t id = 0;
    uint16_t name = 0;        // +0x04: Textnummer des Namens (global.res, Name = die Zahl)
    uint16_t images[3] = {};  // +0x30 grau, +0x34 blass, +0x38 kräftig (Bildtabelle der Oberfläche)
    uint8_t launch = 0;       // +0x3C Startart (Launch)
    uint16_t regen_base = 0, regen_step = 0;
    uint16_t pairs[13][2] = {};                                          // +0x42: Basis und Schritt je Stufe (Pair)
    uint16_t value_base[3] = {}, value_step[3] = {}, value_cap[3] = {};  // +0x76.., Grenze +0x82 (0 keine)
    uint32_t classes = 0;
    uint8_t flags = 0;  // +0x90: 1 nicht zu Pferd, 2 zu Pferd nur mit Bogen, 4 nur zweihändig
};
// Waffenkunst (Tabelle 2): Regeneration L [+0x44] + [+0x40] als float, Schadensfaktor L [+0x54] + [+0x50].
// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding): Felder in der Reihenfolge der Tabelle der Exe, wenige
// hundert Stück
struct WeaponArtRecord {
    uint16_t id = 0;
    uint16_t name = 0;
    uint16_t images[3] = {};
    uint8_t launch = 0;  // +0x4C
    float regen_base = 0, regen_step = 0;
    float factor_base = 0, factor_step = 0;  // +0x50, +0x54
    float b_base = 0, b_step = 0;            // +0x58, +0x5C: je Kunst ein zweiter Wert
    int c_base = 0, c_step = 0;              // +0x60, +0x64: je Kunst eine ganze Zahl
    int distance = 0;                        // +0x48: 100..250 Reichweite, 0 am Ort, unter 0 Sprung
    uint32_t classes = 0;
    uint8_t flags = 0;  // +0x74 wie +0x90 der Zauber
};
// Startart (0x43D190, 0x51D840): worauf eine Kunst geht.
enum Launch : uint8_t {
    kLaunchAny = 0,
    kLaunchEnemy = 1,
    kLaunchFriend = 2,
    kLaunchPoint = 3,
    kLaunchDead = 4,
    kLaunchSelf = 5
};
// Wirkungspaare eines Zaubers (SpellRecord::pairs, +0x42 + 4k).
enum Pair : int {
    kPairPhysical = 0,  // Schäden 0..3 in der Reihenfolge der Schadensarten
    kPairAttack = 4,
    kPairDefense = 5,
    kPairResist = 6,  // 6..9
    kPairSpeed = 10,
    kPairMentalRegen = 11,
    kPairPhysicalRegen = 12
};

const SpellRecord* known_spell(int id);  // alle Zauber der Helden, dazu 8 und 51 (Geschosse der Seraphim)
const WeaponArtRecord* known_weapon_art(int id);
// Basis + Schritt * Stufe eines Wirkungspaars.
int spell_pair(const SpellRecord& s, int pair, int level);
bool is_weapon_art(int id);  // 1000..1103

// Regenerationszeit auf Stufe L (vor Fertigkeiten).
float spell_regeneration(const SpellRecord& s, int level);
float weapon_art_regeneration(const WeaponArtRecord& a, int level);
// Mit Bonusstufen b aus Items: v(L) + (v(L + b) - v(L)) / 2, wenn das mehr ist (0x571080).
float regeneration_with_bonus(float v_level, float v_level_plus_bonus);
// Wert j eines Zaubers: L step + base, an der Grenze gehalten.
int spell_value(const SpellRecord& s, int j, int level);
// Schadensfaktor einer Waffenkunst (0x4D1EB0, Regelfall) und Angriff im Schlag: A (1,3 + 0,125 L).
float weapon_art_damage_factor(const WeaponArtRecord& a, int level);
float weapon_art_attack_factor(int level);
// Anzeige "Schaden x %": floor(100 x - 100 + 0,5) zur Null hin.
int art_percent(float factor);

// Fertigkeiten, die eine Kunst verkürzen (Tabelle in arts.md "The regeneration"), mit ihrer Kurve.
std::vector<int> shortening_skills(int art_id);
SkillCurve shortening_curve(const Balance& b, int skill_id);
// t' = t / (1 + v / 100) je passender Fertigkeit, mindestens 1 s.
float shortened_regeneration(const Balance& b, float t, int art_id, const std::vector<std::pair<int, int>>& skills);

// Tempo der Regeneration (0x5796A0): Zauber (1 + Summe 813 / 100) (1 + a4 / 100), Waffenkünste
// (1 + Summe 814 / 100) (1 + a3 / 100); angezeigte Zeit = Zeit / Tempo.
float spell_regen_speed(int a4, float bonus813 = 0);
float art_regen_speed(int a3, float bonus814 = 0);

// NPC-Kunststufe (0x580A10): floor(L / 5) + 1, Boss * SpellFakBoss, Champion * SpellFakChamp, abgeschnitten.
int npc_art_level(const Balance& b, int creature_level, bool boss, bool champion);

// Zustand einer Kunst des Helden (Eintrag zu 22 Byte, arts.md "A creature's arts").
struct ArtSlot {
    int id = 0;
    int level = 0, bonus = 0;
    float time = 0;       // Regenerationszeit
    float remaining = 0;  // noch zu laufen
    float factor = 1.0f;
    bool ready() const { return remaining <= 0.01f; }  // 0x580DF0
};
// Benutzen (0x562470): addiert die Zeit zur Restzeit jeder Kunst derselben Art (Zauber oder Waffenkunst; 1019 und
// 1085..1087 zählen als Zauber; Fallen 1047..1053 und Bisse 1030..1037 eigene Gruppen), je an ihrer Zeit gehalten.
void use_art(std::vector<ArtSlot>& arts, size_t index);
// Takt (0x562730): Rest -= Faktor Tempo dt, in 0..Zeit.
void tick_arts(std::vector<ArtSlot>& arts, float spell_speed, float art_speed, float dt);

// Kombo (0x5813D0): Zeit 1 + Summe der Schrittzeiten, Tempo 1 + Mittel der Attribute / 100 (a4 für Zauber,
// a3 für Waffenkünste).
float combo_time(const std::vector<float>& step_times);
float combo_speed(const std::vector<int>& step_attributes);

}  // namespace sacred::rules
