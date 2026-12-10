#pragma once
// Sitzungsstatistik in der Anwendung (Karte #3345): füllt die Liste im internen Menü (Zeile "Sitzungsstatistik
// anzeigen") und zeichnet die Schadensanzeige (Einstellung damage_meter, nie im Original-Modus). Gehört zu
// AchievementPlay, das schon am Ereignisbus der Sitzung hängt und seine Aufrufe weiterreicht.
#include "game/session_stats.h"
#include "ui/internal_menu.h"
#include "ui/ui.h"

namespace sacred {

namespace game {
class GameSession;
}

class StatsPlay {
public:
    void attach(game::GameSession& s);
    // Je Bild im laufenden Spiel.
    void update(game::GameSession& s, double dt);
    // Zeilen der Liste, solange sie offen ist.
    void feed(InternalMenu& menu, const game::GameSession& s, bool german) const;
    // Schadensanzeige oben links (die Mitte gehört den Toasts).
    void draw(Ui& ui, bool german) const;
    const game::SessionStats& stats() const { return stats_; }

private:
    game::SessionStats stats_;
};

}  // namespace sacred
