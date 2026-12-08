#pragma once
// Gebietsmusik wie der Tonmanager der Exe (cMSS, docs/module-audio.md "Gebietsmusik"): welche Atmosphäre zu Gebiet,
// Natur und Tageszeit eines Sektors gehört, welches Kampfstück passt und mit welchem Faktor ein Stück läuft. Nur Daten
// und Auswahl, die Streams führt flow::Soundtrack. Gebiet heißt hier das Musikfeld des Sektors (sectors.keyx +0x2D8,
// eine Musik-Kennung), Natur das Feld +0x1D8. Die Tabellen sind aus der Exe abgelesen.
#include <cstdint>

#include "rules/random.h"

namespace sacred::flow {

constexpr double kPeaceTurnSeconds = 180.0;      // 0x8961F0: so lange läuft Musik bzw. Atmosphäre, dann wird gewechselt
constexpr double kPeaceTurnNow = 200.0;          // 0x691310: "jetzt wechseln" setzt die Uhr darüber (0x40690000)
constexpr double kPeaceTurnInFade = 20.0;        // 0x896220: läuft noch eine Blende, geht so viel von der Uhr ab
constexpr double kPeaceTurnAfterFight = 120.0;   // 0x679018: nach langem Kampf wechselt die Musik nach 60 s
constexpr double kCrossfadeSeconds = 7.0;        // 0x69C5EF: Schritt = Ziel * dt * 2,857142925 * 0,05
constexpr double kScriptControlSeconds = 300.0;  // 0x6791D3: SetScriptSoundControle verfällt nach 300 s
constexpr double kFightHoldOffSeconds = 10.0;    // 0x6977FF: nach einem Kampf so lange keine neue Kampfmusik

constexpr uint32_t kMusicDeath = 6505;         // MUSIC_DEATH (0x685414)
constexpr uint32_t kMusicArenaIndoor = 6508;   // ATMOSPOT_ARENA_INDOOR: keine Jingles und keine Kampfmusik
constexpr uint32_t kMusicVillageSiege = 6551;  // MUSIC_VILLAGE_SIEGE_MILITARY: keine Gefahrenjingles
constexpr uint32_t kMusicWrongLevel = 6569;    // MUSIC_WRONGLEVEL: die Gegner sind weit überlegen (0x68D4CC)
// Erste Kennung der Kampfjingles, je 16 am Stück: 01 bis 08 in Tonprofil 1, 09 bis 16 in Profil 2.
constexpr uint32_t kJingleDanger = 6602, kJingleEasy = 6618, kJingleNormal = 6634, kJingleHard = 6650;

// Atmosphäre zu Gebiet und Natur (0x696A90), night: Abend und Nacht. 0: der Ort hat keine, was läuft, läuft weiter.
uint32_t ambient_loop(uint32_t area_music, uint8_t nature, bool night = false);
// Gebiete, in denen es bei der Atmosphäre bleibt (Friedhof, Arenen), kein Wechsel (0x682449, 0x69BD48).
bool area_holds_ambient(uint32_t area_music);
// Dauerschleife auf eigenem Strom über der Atmosphäre (Friedhof, Außenarena; 0x682449 bis 0x68249D), 0: keine.
uint32_t spot_loop(uint32_t area_music);
// Kampfstück der Art 0 bis 2 (0x695E70, Tabelle 0x9DF15C); würfelt wie das Original, bei Nuk-Nuk und Karibik nicht.
uint32_t fight_track(int kind, uint32_t area_music, rules::Random& random);
// Faktor eines Stücks auf seinen Regler (Tabelle, die 0x69AA80 füllt), 1 für alle übrigen.
float track_factor(uint32_t id);

}  // namespace sacred::flow
