#pragma once
// Zeit und Pause ohne Windows-Kopf: Millisekundentakt für Ansichten und Tastenwiederholung, Sekundenzähler für die
// Bildbremse. Windows: GetTickCount, QueryPerformanceCounter, Sleep (auf XP vorhanden); sonst std::chrono.
#include <cstdint>

namespace sacred {

// Millisekunden seit einem festen Zeitpunkt (läuft nach rund 49 Tagen über wie GetTickCount, nur Differenzen nutzen).
uint32_t tick_ms();
// Sekunden seit einem festen Zeitpunkt, hochauflösend und monoton.
double now_seconds();
// Zähler mit hoher Auflösung (Windows: QueryPerformanceCounter), nur als Würfelstart gedacht.
uint64_t high_res_counter();
// Kennung des Prozesses (Windows: GetCurrentProcessId).
uint32_t process_id();
void sleep_ms(uint32_t ms);

}  // namespace sacred
