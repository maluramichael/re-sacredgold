#pragma once
// Charakterwerte: Stufen und Erfahrung, Attribute, Fertigkeitskurve, Leben, Regeneration, Widerstände,
// Angriff/Verteidigung, Schwierigkeitsgrade, Kreaturstufen. Formeln nach OpenSacred docs/re/fight.md und
// character.md (Adressen der GOG-Exe 2.28, dort "confirmed by code" bzw. am Original gemessen) und openheilig
// engine/combat-formulas.md (Linux-Port, gleiche Balance.bin). Herkunft je Formel in docs/module-rules.md.
#include <array>
#include <cstdint>
#include <map>
#include <vector>

#include "rules/balance.h"
#include "rules/gear_burden.h"
#include "rules/item_sets.h"
#include "rules/types.h"

namespace sacred {
struct CreatureRecord;
struct ItemValues;
class HeroTemplate;
}  // namespace sacred

namespace sacred::rules {

// ---- Stufen und Erfahrung (0x57F6E0, 0x57F8D0) ----------------------------------------------------------------
constexpr int kMaxLevel = 216;

// Erfahrung am Ende der Stufe L: floor((L^4 + 40 L^3 + 150 L^2 + 200 L - 90) / 100) * 100.
uint32_t experience_for_level(int level);
// Stufe zu einer Erfahrung (1..216).
int level_for_experience(uint32_t experience);
// Erfahrung bis zur nächsten Stufe (0 auf Stufe 216).
uint32_t experience_to_next_level(uint32_t experience);
// Erfahrung bleibt unter X(216) (0x57E160).
uint32_t clamp_experience(uint64_t experience);

// Punkte je Stufe (0x57E160): ein Attributpunkt; ceil(n/2) Fertigkeitspunkte; jede überschrittene Stufe aus
// skilllearn1..6 (3, 6, 12, 20, 30, 50) öffnet eine weitere Fertigkeit.
// n (0x57ED8C..0x57EDD0): gehaltene Fertigkeiten, noch zu lernende und die seit dem Aufstieg überschrittenen
// skilllearn-Stufen bis zur erreichten.
int skill_points_for_level(int n);
int skills_opened(const Balance& b, int from_level, int to_level);

// Was ein Aufstieg von Stufe from auf to bringt (0x57ED1E..0x57F3D7). held: belegte Fertigkeitsplätze, to_learn:
// vorher noch zu lernende.
struct LevelPoints {
    int attribute = 0, skill = 0, to_learn = 0;
};
LevelPoints points_for_levels(const Balance& b, int from_level, int to_level, int held, int to_learn);

constexpr int kSkillSlots = 8;
constexpr int kSkillBaseCap = 255;  // Byte (0x5824A0)

// ---- Fertigkeitskurve (0x566070) ---------------------------------------------------------------------------
// v(s) = off + 2 (w - off) (1 - 1 / (1 + (s - 1) / S)), 0 unter Stufe 1; Prozent.
float skill_curve(const SkillCurve& c, int level);

// ---- Attribute (0x5796A0) ---------------------------------------------------------------------------------
// Stufenfaktor F = (156 - BalStatOff) L / 156 + BalStatOff + 9.
float level_factor(float bal_stat_off, int level);
// a = e + b + floor(b (L - 1) / 10) + Itemboni, nicht unter 0.
int grown_attribute(int base, int level, int spent = 0, int items = 0);

// NPC-Fertigkeiten (0x564D60): Zahl der Plätze nach Stufe, jeder auf Stufe floor(L / 3).
int npc_skill_slots(int level);

// ---- Leben (0x5658F0) -------------------------------------------------------------------------------------
// Grundleben aus den Grundwerten b0, b3 und den Attributen a0, a3 (Gleitkomma doppelt, abgeschnitten).
int base_health(int b0, int b3, int a0, int a3, int level);
// Stufenkurve der Nicht-Helden aus HP_s/HP_w (ohne Abzug der Bandgrenze, wie das Original).
float health_level_curve(const Balance& b, int level);

struct HealthInput {
    int b0 = 0, b3 = 0, a0 = 0, a3 = 0, level = 1;
    int constitution = 0;  // Fertigkeit 10, Stufe (Basis + Bonus)
    bool hero = true;      // Helden ohne Stufenkurve und ProzHP
    bool boss = false, champion = false;
    int creature_type = 0;   // 701, 137, 53: Bossfaktor x3
    int creature_class = 0;  // Klasse 10: zusätzlicher Faktor nach Schwierigkeit
    bool item_104 = false;   // Itemwirkung 104 (+4 %)
    Difficulty difficulty = Difficulty::Bronze;
};
int max_health(const Balance& b, const HealthInput& in);

// ---- Regeneration (0x562730, 0x566070 Fall 10) ------------------------------------------------------------
// Wert = 2 a3 mal Faktor der Fertigkeit 10 (abgeschnitten); feindliche Kreaturen auf Platin 1,5 a3, Niob a3.
int regeneration_value(int a3, float constitution_factor = 1.0f, Difficulty d = Difficulty::Bronze,
                       bool hostile_creature = false);
enum class RegenSituation { InFight, EnemyNear, NoEnemy };
int regeneration_rate(const Balance& b, RegenSituation s);  // RegInFight 36, RegEnemyNear 48, RegNoEnemy 128
// Sammler je Welttakt: acc = floor(acc + Wert Rate dt) bei 0 < Leben < Max, sonst 0; ab 4096 gibt er acc >> 12
// und behält acc & 0x3FF (zehn Bits, Eigenheit des Originals).
struct RegenAccumulator {
    int acc = 0;
    int tick(int value, int rate, float dt, int health, int max_health);
};

// ---- Widerstände, Angriff, Verteidigung, Schadensfaktoren --------------------------------------------------
// Eingabe für die Neuberechnung eines Kämpfers (0x5796A0).
struct StatInput {
    int level = 1;
    std::array<int, kAttributes> base{};       // b: Creature.pak +0x0C
    std::array<int, kAttributes> spent{};      // e: verteilte Punkte
    std::array<int, kAttributes> item_attr{};  // g: Attributboni der Items und Sets (815..820)
};

std::array<int, kAttributes> attributes_of(const StatInput& in);

// Widerstand je Art vor Fertigkeit 11: physisch (a3 + a1) / 22, Feuer a2 / 17, Magie a4 / 17, Gift (a5 + a1) / 25,
// plus flat (Items, Kreaturboni), mal 1 + (F b1 / 10 + e1 + g1) / BalChar{P,F,M,G}R (+ armor_skill / 100, vermutet)
// + factor_add (Itemboni 805..808 mit Bit 15, Sets; +0xD6).
PerKind resistances(const Balance& b, const StatInput& in, const std::array<int, kAttributes>& a,
                    const PerKind& flat = {}, float armor_skill = 0, const PerKind& factor_add = {},
                    PerKind* factors = nullptr);
// Attributanteile des Schadensfaktors +0xA6 (ohne Fertigkeiten): physisch (F b0 / 10 + e0 + g0) / BalCharPD,
// beim Fernkampf mit b2/e2/g2; Feuer (F (b0 + b2) / 10 + 2 (e0 + e2) + g0 + g2) / FD; Magie (F b4/10 + e4 + g4) / MD;
// Gift (F (b1 + b5) / 10 + 2 (e1 + e5) + g1 + g5) / GD.
PerKind attribute_damage_parts(const Balance& b, const StatInput& in, bool ranged = false);
// A = (a0 + a2) / 2, D = 0,2 a0 + 0,8 a2 (Zeile 50, 50, 100, 20, 80, 100 der Tabelle 0x956C80).
float base_attack(const std::array<int, kAttributes>& a);
float base_defense(const std::array<int, kAttributes>& a);

// ---- Kämpferblock ----------------------------------------------------------------------------------------
// Was ein Schlag vom Kämpfer braucht (Angriffssatz 0x568D70): Schaden je Art (schon mal Faktor), Widerstände,
// A und D, Tempo. Erzeugt von compute_creature_block bzw. compute_hero_block.
// Ein Fertigkeitsplatz eines Helden.
struct SkillSlot {
    int id = 0;     // 1..33 (Text 9399 + id)
    int level = 0;  // Basis + Bonus
};

// Levels for more than one art: for each, for each spell, for each combat art.
struct AllArtsBonus {
    int every = 0, spells = 0, weapon_arts = 0;
};

struct ItemEffects {
    float leech = 0, sacrifice = 0, split = 0;
    float terror = 0, sight = 0, cage = 0, gold = 0;
    float stonewall = 0, stun = 0, exorcism = 0;
    float light = 0, gold_shield = 0, rage = 0, alchemy = 0;
};

struct ItemEffect {
    uint32_t id = 0;
    uint16_t condition = 0;
    float value = 0;
};

struct AttackRecord {
    PerKind damage_min{}, damage_max{}, resistance{};
    float attack = 0, defense = 0;
};

struct CombatBlock {
    ItemEffects effects;
    int wound_ten = 0, wound_six = 0, fireball_chance = 0;
    int level = 1;
    bool hero = false;
    int creature_type = 0;
    int creature_class = 0;
    std::array<int, kAttributes> attributes{};
    std::vector<ItemEffect> foe_bonuses;
    PerKind damage_min{}, damage_max{}, resistance{};
    float attack = 0, defense = 0;
    bool ranged = false, mounted = false;
    float unscaled_attack = 0, unscaled_defense = 0;
    PerKind resistance_factor{1, 1, 1, 1};
    PerKind damage_factor{1, 1, 1, 1};            // +0x96 + +0xA6
    PerKind spell_factor{1, 1, 1, 1};             // +0x96 + +0xB6: Schäden der Zauber (nur Held)
    float attack_factor = 1, defense_factor = 1;  // +0xE6, +0xEA
    int attack_speed = 140;                       // +0x3C
    int cast_speed = 120;                         // +0x3E
    int pace = 130;                               // +0x40
    int max_health = 0;
    std::array<uint8_t, kDamageKinds * kDifficulties> damping{};  // Creature.pak +0x42 [Art][Schwierigkeit]
    bool boss = false, champion = false;
    std::vector<SkillSlot> skills;  // Held: mit dem Anteil der Items, Reihenfolge wie HeroInput::skills
    // Held, aus Items und Sets (rules/runes.h legt die Boni auf die Künste):
    std::map<int, int> art_bonus;                         // Items: Wirkung (Kunst) -> Stufen
    std::map<int, int> set_art_bonus;                     // Sets: Kunst -> Stufen
    AllArtsBonus all_arts;                                // Sets, 844, 845: every art or every one of a kind
    int health_regen_base = 0;                            // Twice physical regeneration before gear (0x579C3C)
    float health_regen_bonus = 0;                         // Constitution, percent
    float spell_regen_bonus = 0, art_regen_bonus = 0;     // Percent from gear, sets and Meditation
    int luck = 0;                                         // 840
    float experience_percent = 0, experience_factor = 1;  // 843, Set 19
    float critical = 0;                                   // 859
    float magic_defence = 0;                              // 858, items and sets (0x561860): turns creature spells aside
    float day_speed = 1, night_speed = 1;                 // 851, 850: speed of the clock (game/clock.h clock_speed)
    bool animals_are_foes = false;                        // 864 (game/animal_foes.h)
};

AttackRecord attack_record(const CombatBlock& wearer, const CombatBlock& foe);

// Was eine Kreatur in den Händen hält; leer: unbewaffnet.
struct CreatureGear {
    std::vector<const ItemValues*> items;  // gemachte Gegenstände (Wertesätze)
    // Waffenklasse ungleich 0 oder etwas in der rechten Hand (0x5796C7..0x5796F7): dann zählen die Schadensboni aus
    // Creature.pak und der waffenlose Schaden nicht, nur der Schaden der Gegenstände.
    bool armed = false;
    bool ranged = false;    // Waffenklasse 7, 12, 13, 14 (0x54A2A0)
    int weapon_skill = 24;  // weapon_skill_for
    GearBurden burden;      // gear_burden of the items
};
// Fertigkeit, die zu dem gehört, was eine Figur hält (0x578ED0, items und fight.md): 6 zwei Waffen, 13 Klasse oder
// Familie 10, 24 unbewaffnet, 4 Familie unter 5 oder 10, 5 Familien 5, 6, 22, 3 Familien 21, 23, 24, 7 Klassen 7, 12,
// 13, 14, sonst 0. family: Bits 8..15 der Flags des Wertesatzes.
int weapon_skill_for(int weapon_class, int family, bool two_weapons);
// The skill a weapon asks for by itself, in the hand or not (0x578ED0 with a type).
int weapon_skill_of(int weapon_kind, int family);

// A creature hostile to the heroes is stronger on Platinum and Niobium (0x579B27 to 0x579C42): base value 3 of its
// record times 1.5 or 2 before the attribute grows from it, attack speed 170 or 200 and pace 160 or 190 before the
// bonuses. All others, followers too, keep start_speeds: raised is false for them and below Platinum.
struct FoeBonus {
    bool raised = false;
    float phys_regen = 1;
    int attack_speed = 0, pace = 0;  // only when raised
};
FoeBonus foe_bonus(Difficulty d, bool hostile);
bool raises_foes(Difficulty d);  // Platinum and Niobium

// Kreatur auf Stufe L: Attribute, Kreaturboni (+0x2A, +0x36), Schaden der Waffe oder waffenlos, Widerstände, A, D,
// Tempo, Leben (mit Stufenkurve und ProzHP der Schwierigkeit).
CombatBlock compute_creature_block(const Balance& b, const CreatureRecord& c, int level,
                                   Difficulty d = Difficulty::Bronze, bool boss = false, bool champion = false,
                                   const CreatureGear& gear = {}, bool hostile = true);

struct HeroInput {
    int hero_class = kSeraphim;
    StatInput stats;
    std::vector<SkillSlot> skills;
    std::vector<const ItemValues*> equipped;  // angelegte Items (Wertesätze)
    bool ranged = false;
    bool shield = false;  // Parieren nimmt dann PS statt P
    // Waffenfertigkeit, die zur Waffe in der Hand gehört (3, 4, 5, 6, 7, 13; 24 unbewaffnet). Die Zuordnung
    // Waffenart -> Fertigkeit ist in den Quellen nicht ausgeschrieben (offen); der Aufrufer legt sie fest.
    int weapon_skill = 0;
    SetSums sets;             // getragene Sets (rules::set_sums); Kreaturen haben keine
    bool night_form = false;  // Nachtform der Vampirin: 15 weniger auf jedes Tempo (0x57CA2E)
    float speed_factor = 1;   // of running arts, on all three speeds
    GearBurden burden;        // gear_burden of what is worn
};
// Held: Items zuerst (801..820), dann Sets, dann Fertigkeiten; Kurven nach Balance.bin.
CombatBlock compute_hero_block(const Balance& b, const CreatureRecord& class_record, const HeroInput& in);

// Attributwert eines Bonus: Wert * Attribut ganzzahlig, dann * 0,01 (0x568C40).
float scaled_bonus(int value, int attribute);

// ---- Schwierigkeit ----------------------------------------------------------------------------------------
struct DifficultyRules {
    float proz_aw = 1, proz_hp = 1, proz_dmg = 1, proz_res = 1, proz_exp = 1;
    int off_level = 0, level_kap = 0, off_level_proz = 0, base_off_level = 0;
};
DifficultyRules difficulty_rules(const Balance& b, Difficulty d);

// Kreaturstufe hoch (0x552230): floor(L (1 + (P + x) / 100) + B + 0,5), mindestens 1.
int scale_level(int level, int off_level_proz, int base_off_level, int survival_bonus = 0);
// zurück auf Bronze (0x5522D0): bis B 1, sonst round((L - B) / (1 + P / 100)), mindestens 1.
int bronze_level(int level, int off_level_proz, int base_off_level);
// The curve of the survival bonus in percent: 100 (1 - 1 / (1 + (m - 1) / 120)) after m full minutes in combat stance
// since the hero's last death (the counter +0x570C, 0x424A60), 0 before the first.
float survival_curve(int minutes);
// Überlebensbonus x = floor(0,1 * 100 (1 - 1 / (1 + (m - 1) / 120))) nach gespielten Minuten m.
int survival_bonus(int minutes);
// Goldverlust beim Tod: floor(gold / n), n = 20, 10, 7, 5, 2 (0x53E4A8).
uint32_t death_gold_toll(uint32_t gold, Difficulty d);

// ---- Heldenvorlagen ---------------------------------------------------------------------------------------
// Fertigkeiten, die der Held jetzt lernen kann (0x581070): die 16 Bytes ab Creature.pak +0x16 der Klasse ohne die
// gehaltenen, die ersten acht.
std::vector<int> learnable_skills(const CreatureRecord& class_record, const std::vector<SkillSlot>& held);

// Startwerte aus einer Vorlage Templates/Hero0*.ptx: Klasse, Stufe, Erfahrung, Gold, Grundwerte, verteilte Punkte,
// Fertigkeiten, angelegte Items (Wertesätze aus dem Inventar 0xC8 über die Objektkennungen der Ausrüstung).
struct CharacterSheet {
    int hero_class = 0;
    int level = 1;
    uint32_t experience = 0;
    uint32_t gold = 0;
    StatInput stats;
    std::vector<SkillSlot> skills;
    std::array<uint32_t, 19> equipment_types{};  // Typ je Ausrüstungsplatz (0 leer)
    std::vector<ItemValues> equipped;            // in Platzreihenfolge
};
CharacterSheet sheet_from_template(const HeroTemplate& t, const CreatureRecord& class_record);
HeroInput hero_input(const CharacterSheet& s);

}  // namespace sacred::rules
