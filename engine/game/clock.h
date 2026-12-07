#pragma once
// Spieluhr. Eine Quelle: die Spielzeit der Sitzung (docs/architecture.md "Time and jumps"); die Anzeige und die
// Zeitgeber der Skripte rechnen beide hieraus.
#include <cstdint>

namespace sacred::game {

constexpr double kGameSecondsPerSecond = 24.0;  // Takt der Uhr (OpenSacred docs/re/daynight.md)
constexpr int kNewClockMinutes = 8 * 60;        // eine neue Uhr zeigt 08:00 (ebenda)
constexpr int kMinutesPerDay = 24 * 60;

// Vollendete Spielminuten seit dem neuen Spiel.
inline int64_t game_minutes(double seconds) {
    return int64_t(seconds * kGameSecondsPerSecond / 60.0);
}

}  // namespace sacred::game
