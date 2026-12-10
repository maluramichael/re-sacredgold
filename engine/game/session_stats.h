#pragma once
// Sitzungsstatistik, Beute-Protokoll und Schadensanzeige (Karte #3345, docs/module-events.md): hört auf den
// Ereignisbus der Sitzung und liest je Bild die Schadenszähler des Kampfs. Zählt nur und ändert nichts am Spiel; eine
// neue Sitzung (neues Spiel, Laden) beginnt bei null.
#include <cstddef>
#include <cstdint>
#include <deque>
#include <utility>

#include "events/events.h"

namespace sacred::game {

// Ein aufgehobener Gegenstand; at sind die Sekunden der Sitzung, quality wie events::ItemFound.
struct LootEntry {
    uint32_t type = 0;
    int quality = 0, level = 0;
    double at = 0;
};

struct SessionCounts {
    int64_t kills = 0, bosses = 0, champions = 0, deaths = 0, quests = 0, items = 0;
    int64_t gold_gained = 0, gold_spent = 0;
    int64_t dealt = 0, taken = 0;  // Schaden
};

class SessionStats {
public:
    static constexpr size_t kLoot = 50;   // Einträge im Beute-Protokoll
    static constexpr double kWindow = 5;  // Sekunden, über die der Schaden je Sekunde gemittelt wird

    // Setzt alles auf null und meldet sich am Bus an; der Bus darf nicht länger leben als dieses Objekt.
    void attach(events::Bus& bus);
    // Je Bild im laufenden Spiel: dt Sekunden und die laufenden Summen des Kampfs. Der erste Aufruf merkt sich nur den
    // Ausgangsstand (ein geladener Spielstand bringt seine Summen mit).
    void frame(double dt, int64_t dealt_total, int64_t taken_total);

    double seconds() const { return seconds_; }
    const SessionCounts& counts() const { return counts_; }
    double dps() const;
    // Neueste zuerst.
    const std::deque<LootEntry>& loot() const { return loot_; }

private:
    void on(const events::Event& e);
    SessionCounts counts_;
    std::deque<LootEntry> loot_;
    std::deque<std::pair<double, int64_t>> hits_;  // (Zeitpunkt, Schaden) im Fenster
    double seconds_ = 0;
    int64_t last_dealt_ = 0, last_taken_ = 0;
    bool primed_ = false;
};

}  // namespace sacred::game
