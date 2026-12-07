#pragma once
// Gebietsmusik wie der Tonmanager der Exe (cMSS, docs/module-audio.md "Gebietsmusik"): welche Atmosphäre zu Gebiet und
// Natur eines Sektors gehört und mit welchem Faktor ein Stück läuft. Nur Daten und Auswahl, die Streams führt
// flow::Soundtrack. Gebiet heißt hier das Musikfeld des Sektors (sectors.keyx +0x2D8, eine Musik-Kennung), Natur das
// Feld +0x1D8. Beide Tabellen sind aus der Exe abgelesen, nur die Spalte für den Tag: die Engine kennt noch keine
// Nacht.
#include <cstdint>

namespace sacred::flow {

constexpr double kPeaceTurnSeconds = 180.0;      // 0x8961F0: so lange läuft Musik bzw. Atmosphäre, dann wird gewechselt
constexpr double kPeaceTurnNow = 200.0;          // 0x691310: "jetzt wechseln" setzt die Uhr darüber (0x40690000)
constexpr double kPeaceTurnInFade = 20.0;        // 0x896220: läuft noch eine Blende, geht so viel von der Uhr ab
constexpr double kCrossfadeSeconds = 7.0;        // 0x69C5EF: Schritt = Ziel * dt * 2,857142925 * 0,05
constexpr double kScriptControlSeconds = 300.0;  // 0x6791D3: SetScriptSoundControle verfällt nach 300 s

// Atmosphäre am Tag zu Gebiet und Natur (0x696A90), 0: der Ort hat keine, was läuft, läuft weiter.
uint32_t ambient_loop(uint32_t area_music, uint8_t nature);
// Gebiete mit eigener Dauerschleife (Friedhof, Arenen): es bleibt bei der Atmosphäre, kein Wechsel (0x682449).
bool area_holds_ambient(uint32_t area_music);
// Faktor eines Stücks auf seinen Regler (Tabelle, die 0x69AA80 füllt), 1 für alle übrigen.
float track_factor(uint32_t id);

}  // namespace sacred::flow
