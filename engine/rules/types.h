#pragma once
// Gemeinsame Grundtypen der Spielregeln (Paket rules, docs/module-rules.md). Keine Windows-Header, keine
// Abhängigkeit außer gamedata; alles ohne Fenster testbar.
#include <array>
#include <cstdint>

namespace sacred::rules {

// Schwierigkeit wie die Ganzzahl bei 0x182EE44 (OpenSacred fight.md "The difficulty").
enum class Difficulty : uint8_t { Bronze = 0, Silver = 1, Gold = 2, Platinum = 3, Niobium = 4 };
constexpr int kDifficulties = 5;

// Faktor f je Schwierigkeit für Magie-Boni, den Schlag und Setboni (0x51CEF0, 0x55E070, 0x55E0F0):
// 1,0 1,34 1,67 2,0 2,34.
float difficulty_factor(Difficulty d);

// Schadensarten in der Reihenfolge aller Tabellen: physisch, Feuer, Magie, Gift.
enum DamageKind : int { kPhysical = 0, kFire = 1, kMagic = 2, kPoison = 3 };
constexpr int kDamageKinds = 4;
using PerKind = std::array<float, kDamageKinds>;

// Attribute a0..a5 in der Reihenfolge von Creature.pak +0x0C und der Werte (OpenSacred character.md):
// Stärke, Widerstand (Ausdauer), Geschick, physische Regeneration, mentale Regeneration, Charisma.
enum Attribute : int { kStrength = 0, kEndurance = 1, kDexterity = 2, kPhysRegen = 3, kMagRegen = 4, kCharisma = 5 };
constexpr int kAttributes = 6;

// Heldenklassen = Kreaturtyp der Vorlage (docs/module-gamedata.md): 1 Seraphim, 2 Gladiator, 3 Magier,
// 4 Dunkelelf, 5 Waldelfe, 6/7 Vampirin Tag/Nacht, 8 Zwerg, 9 Dämon (OpenSacred arts.md "Hero type numbers").
enum HeroClass : int {
    kSeraphim = 1,
    kGladiator = 2,
    kMage = 3,
    kDarkElf = 4,
    kWoodElf = 5,
    kVampiressDay = 6,
    kVampiressNight = 7,
    kDwarf = 8,
    kDaemon = 9
};

// Klassenbit in ItemValues::flags (+0x04) und den Kunst-Tabellen (OpenSacred items.md, arts.md).
uint32_t hero_class_bit(int hero_class);
constexpr uint32_t kAllHeroesMask = 0xC0003F;

}  // namespace sacred::rules
