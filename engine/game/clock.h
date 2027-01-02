#pragma once
// Spieluhr. Eine Quelle: die Spielzeit der Sitzung (docs/architecture.md "Time and jumps"); die Anzeige, die Weltfarbe
// und die Zeitgeber der Skripte rechnen alle hieraus.
#include <cstdint>

namespace sacred::game {

constexpr double kGameSecondsPerSecond = 24.0;  // Takt der Uhr (OpenSacred docs/re/daynight.md)
constexpr int kNewClockMinutes = 8 * 60;        // eine neue Uhr zeigt 08:00 (ebenda)
constexpr int kMinutesPerDay = 24 * 60;

// Speed of the clock at that minute of the day with the hero's pieces (effects 851 and 850): the day's from 07:00 to
// 19:59, else the night's (0x4176C0).
inline double clock_speed(int minute, double by_day, double by_night) {
    const int hour = minute / 60;
    return hour >= 7 && hour <= 19 ? by_day : by_night;
}

// Vollendete Spielminuten seit dem neuen Spiel.
inline int64_t game_minutes(double seconds) {
    return int64_t(seconds * kGameSecondsPerSecond / 60.0);
}

// Tag und Nacht (docs/module-game.md "Tag und Nacht", an der Exe gelesen).
// Stufe der Nacht zur Minute des Tages: 0 Tag, 255 Nacht, dazwischen 2,125 je Minute, abgeschnitten (0x41C2D0, die
// Zeiten 03:20, 05:20, 20:20 und 22:20 aus 0x417F00).
inline int night_level(int minute) {
    if (minute < 200 || minute > 1340) return 255;
    if (minute <= 320) return (320 - minute) * 17 / 8;
    if (minute >= 1220) return (minute - 1220) * 17 / 8;
    return 0;
}

// Tageszeit mit den Nummern, die der Tonmanager führt (+0xA34): Tag 320 < t < 1220 (0x41BA60), Abend 1220 bis 1340
// (0x41BB50), Nacht t < 200 oder t > 1340 (0x41BAB0), Morgen 200 bis 320 (0x41BB00).
enum class DayPhase : uint8_t { Day = 0, Dusk = 1, Night = 2, Dawn = 3 };

inline DayPhase day_phase(int minute) {
    if (minute < 200 || minute > 1340) return DayPhase::Night;
    if (minute <= 320) return DayPhase::Dawn;
    if (minute >= 1220) return DayPhase::Dusk;
    return DayPhase::Day;
}

// Farbe (0xFFRRGGBB), mit der die Welt zu dieser Uhrzeit multipliziert wird; weiß am Tag. Fern jeder Lichtquelle:
// die Nachtfarbe (104, 104, 106) der Rampe bei Lichtstufe 32 und NIGHT_DARKNESS 50 (0x418884), dazu 255 minus Stufe
// der Nacht, höchstens 255 (0x41B8FA).
inline uint32_t world_light(double day_minutes) {
    const int day = 255 - night_level(int(day_minutes) % kMinutesPerDay);
    const auto channel = [day](int night) { return uint32_t(night + day > 255 ? 255 : night + day); };
    return 0xff000000u | channel(104) << 16 | channel(104) << 8 | channel(106);
}

}  // namespace sacred::game
