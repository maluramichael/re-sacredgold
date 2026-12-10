#pragma once
// Erfolge der Anwendung (Karte #3344, docs/module-events.md): verbindet den Zähler der Sitzung (game/achievements.h)
// mit Einstellung, Konto-Datei, Toast und Liste. Wie autosave_play.h kennt der Zähler weder Fenster noch Datei, hier
// stehen nur die Bedingungen eines Bildes und das Schreiben des Kontos.
//
// Gilt nie im Original-Modus (damit nie im Autopiloten, der ihn erzwingt) und nie als Gast oder Host einer
// Mehrspielersitzung. Am selben Ereignisbus hängt die Sitzungsstatistik (stats_play.h), sie läuft über dieses Objekt
// mit. Das Konto (achievements.json neben der Ini) schreibt es nicht im Hintergrundmodus, unter einem
// Testskript und nicht aus einer Partie, in der ein Cheat gewirkt hat (GameSession::cheated): deren Zähler stehen im
// Stand des Helden, aber nicht im Gedächtnis des Rechners.
#include <string>
#include <vector>

#include "game/achievement_account.h"
#include "game/achievement_defs.h"
#include "hud/achievement_toast.h"
#include "stats_play.h"
#include "ui/internal_menu.h"
#include "ui/settings.h"

namespace sacred {

class Vfs;
class Ui;
namespace game {
class GameSession;
}

// Was die Anwendung von diesem Bild weiß.
struct AchievementContext {
    bool original_mode = false;
    bool multiplayer = false;
    bool persist = true;  // Konto schreiben erlaubt (nicht im Hintergrund, nicht unter einem Testskript)
    bool german = false;
    double dt = 0;  // Sekunden dieses Bildes (Sitzungsstatistik)
};

class AchievementPlay {
public:
    // Neue Sitzung: Definitionen (eingebaut, Spielordner, Mods) und Konto laden, auf Erfolge hören.
    void attach(game::GameSession& s, const Vfs& vfs, const std::string& ini_path);
    // Sitzung zu: Toasts weg.
    void reset();
    // Je Bild im Spiel, vor dem Zeichnen: stellt den Zähler nach Einstellung und Ort.
    void update(game::GameSession& s, const UiSettings& settings, const AchievementContext& where);
    // Toast und Schadensanzeige zeichnen (über der Oberfläche).
    void draw(Ui& ui, double dt) {
        if (meter_) stats_.draw(ui, where_.german);
        toasts_.frame(ui, dt);
    }
    // Liste im Menü, solange sie offen ist.
    void feed(InternalMenu& menu, const game::GameSession& s) const;
    const hud::AchievementToasts& toasts() const { return toasts_; }
    const game::AchievementAccount& account() const { return account_; }
    const game::SessionStats& stats() const { return stats_.stats(); }

private:
    void unlocked(const game::GameSession& s, const game::AchievementDef& def);
    hud::AchievementToasts toasts_;
    game::AchievementAccount account_;
    std::string account_path_;
    AchievementContext where_;
    StatsPlay stats_;
    bool meter_ = false;
};

}  // namespace sacred
