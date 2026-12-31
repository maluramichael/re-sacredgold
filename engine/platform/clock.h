#pragma once
// Zeit und Pause ohne Windows-Kopf: Millisekundentakt für Ansichten und Tastenwiederholung, Sekundenzähler für die
// Bildbremse. Windows: GetTickCount, QueryPerformanceCounter, Sleep (auf XP vorhanden); sonst std::chrono.
#include <cstdint>

namespace sacred {

// Millisekunden seit einem festen Zeitpunkt (läuft nach rund 49 Tagen über wie GetTickCount, nur Differenzen nutzen).
uint32_t tick_ms();
// Sekunden seit einem festen Zeitpunkt, hochauflösend und monoton.
double now_seconds();
// Counter of high resolution (Windows: QueryPerformanceCounter), for durations and as a random seed.
uint64_t high_res_counter();
// Counts of high_res_counter() per second.
uint64_t high_res_frequency();
// Seconds from one counter value to a later one. The difference is taken in integers, so a small step stays exact
// however long the machine has been up.
inline double counter_seconds(uint64_t from, uint64_t to, uint64_t frequency) {
    return double(to - from) / double(frequency);
}
// Kennung des Prozesses (Windows: GetCurrentProcessId).
uint32_t process_id();
void sleep_ms(uint32_t ms);

}  // namespace sacred
