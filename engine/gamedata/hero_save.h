#pragma once
// Heldendateien des Originals, save/hero00.pax bis hero07.pax: die Helden der Charakterliste (Unterwelt-Feldzug).
// Gleicher AMH-Aufbau wie die Vorlagen Templates/Hero0*.ptx (gamedata/hero_template.h liest beide); die Liste braucht
// nur die Übersicht 0xC3. Die Nummer der Datei ist der Sockel der Liste, acht Plätze (Original: SAVE\HERO%.2d.PAX
// für 0 bis 7, 0x70C4A0, OpenSacred docs/re/underworld.md "The eight slots").
// Belegt an hero06.pax (Zwerg) und hero07.pax (Dämonin) der GOG-Fassung durch tests/test_hero_save.cpp.
#include <string>
#include <vector>

#include "gamedata/hero_template.h"

namespace sacred {

constexpr int kHeroSaveSlots = 8;

struct HeroSave {
    int slot = 0;      // 0..7
    std::string path;  // volle Datei, zum Starten des Spiels erneut gelesen
    HeroSummary summary;
};

// Ordner der Heldendateien: <spiel>/save, wie das Original. Fehlt der Ordner (ausgepacktes Setup, in dem GOG noch
// nichts kopiert hat), die Beigabe <spiel>/__support/save/save (eigene Festlegung, docs/abweichungen.md).
std::string hero_save_dir(const std::string& game_dir);

// Die lesbaren Dateien des Ordners nach Platz; unlesbare und solche ohne bekannte Klasse fehlen (Log).
std::vector<HeroSave> load_hero_saves(const std::string& dir);

// Zahl der wählbaren Schwierigkeiten eines Helden aus seinen Siegen je Schwierigkeit: bis eine über der höchsten
// gewonnenen, mindestens Bronze und Silber, höchstens bis Niob (0x6F4F20, OpenSacred docs/re/fight.md "What opens
// the levels").
int hero_save_difficulties(const HeroSummary& s);

}  // namespace sacred
