#pragma once
// Künste der Klassen jenseits der Seraphim (#3708): je Kunst Bewegungsplatz, Tempo, Anteil der Bewegung bis zur Tat
// und Töne, Nachschlagen für game/arts.cpp. Die Abläufe selbst liegen in game/arts_<klasse>.cpp als Teile von
// HeroArts. Belege je Kunst in docs/module-combat.md "Kampfkünste im Spiel", Quelle OpenSacred docs/re/arts.md
// (dort an der GOG-Exe 2.28 gelesen; hier nicht selbst nachgeprüft, kein Code übernommen).
#include <cstdint>

#include "game/arts.h"

namespace sacred::game {

// Marke einer Wirkung (HeroArts::Effect::flags): der Held ist für Kreaturen unsichtbar (Wasserform, Zauber 4).
constexpr uint32_t kEffectUnseen = 1;

struct ArtMotion {
    ArtStyle style = ArtStyle::None;
    int slot = 0;               // Bewegungsplatz (0 ein Angriffsschlag)
    float rate = 1.0f;          // Faktor des Tempos
    bool attack_speed = false;  // Angriffstempo (sonst 100; Zauber cast_speed)
    double share = 0.35;        // Zauber: Anteil der Bewegung, der noch aussteht, wenn er wirkt (0x521D60)
    uint16_t cast_sound = 0;    // Ton zu Beginn des Wirkens
    uint16_t act_sound = 0;     // Ton bei der Tat
    uint16_t start_sound = 0;   // Ton zum Beginn der Bewegung (Waffenkünste)
    bool assumed = false;       // nur vermutet
};

// Je Klasse: gehört die Kunst ihr, füllt m und liefert true. weapon_class ist die Waffenklasse der Hand.
bool gladiator_motion(int id, int weapon_class, ArtMotion& m);
bool mage_motion(int id, int weapon_class, ArtMotion& m);
bool dark_elf_motion(int id, int weapon_class, ArtMotion& m);
bool wood_elf_motion(int id, int weapon_class, ArtMotion& m);
bool dwarf_motion(int id, int weapon_class, ArtMotion& m);
bool daemon_motion(int id, int weapon_class, ArtMotion& m);
bool vampiress_motion(int id, int weapon_class, ArtMotion& m);
// Die erste Klasse, die die Kunst kennt.
bool class_motion(int id, int weapon_class, ArtMotion& m);

}  // namespace sacred::game
