#pragma once
// Zähler und Erfolge je Held (Karte #3344, docs/module-events.md): hört auf den Ereignisbus der Sitzung
// (events/events.h), führt je Erfolg einen Zähler und meldet, wenn das Ziel erreicht ist, genau einmal. Der Stand
// gehört zum Helden und steht als freiwilliger Abschnitt "ACH1" im Spielstand (nur wenn es etwas zu sagen gibt, wie die
// Cheat-Marke "CHT1": Stände ohne Abschnitt bleiben byte-gleich, ältere Stände laden ohne ihn).
//
// Ein modernes Extra: gilt nie im Original-Modus. Solange set_active(false) steht (Vorgabe), zählt und meldet nichts.
// Die Anwendung stellt es je Bild nach Einstellung, Original-Modus und Spielzustand (achievements_active).
// Ohne Fenster, ohne Sitzung, ohne Zeit und ohne Zufall: der Zähler hängt nur an den Ereignissen.
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "events/events.h"
#include "game/achievement_defs.h"
#include "game/savegame.h"

namespace sacred::game {

// Gilt die Einstellung jetzt? Nie im Original-Modus (auch nicht im Autopiloten, der ihn erzwingt).
inline bool achievements_active(bool setting, bool original_mode) {
    return setting && !original_mode;
}

constexpr uint32_t kAchievementSaveTag = save_tag('A', 'C', 'H', '1');

class Achievements {
public:
    // Der Zustand, den ein Spielstand trägt.
    struct Stage {
        std::map<std::string, int64_t> value;  // Zähler je Kennung (auch von Erfolgen, die es nicht mehr gibt)
        std::set<std::string> unlocked;
        std::set<int32_t> quests;
        std::set<int32_t> regions;
    };
    using UnlockFn = std::function<void(const AchievementDef&)>;

    // Meldet sich am Bus an und beim Zerstören wieder ab; der Bus muss länger leben.
    explicit Achievements(events::Bus& bus);
    ~Achievements();
    Achievements(const Achievements&) = delete;
    Achievements& operator=(const Achievements&) = delete;

    void set_definitions(std::vector<AchievementDef> defs) { defs_ = std::move(defs); }
    const std::vector<AchievementDef>& definitions() const { return defs_; }
    void set_active(bool on) { active_ = on; }
    bool active() const { return active_; }
    // Wird mit jedem neu erreichten Erfolg gerufen (Toast, Konto), mitten im Verteilen des Ereignisses.
    void set_on_unlock(UnlockFn f) { on_unlock_ = std::move(f); }

    // Wert des Zählers (auch über dem Ziel), 0 ohne Eintrag.
    int64_t value(const std::string& id) const;
    bool unlocked(const std::string& id) const { return state_.unlocked.count(id) != 0; }
    // Zahl der erreichten Erfolge, die es in den Definitionen gibt.
    size_t unlocked_count() const;
    const Stage& stage() const { return state_; }

    // Nichts zu speichern: kein Zähler, kein Erfolg, keine Menge.
    bool empty() const;
    // Abschnitt für save_session (extra); nur sinnvoll, wenn !empty().
    SaveSection section() const;
    // Liest den Abschnitt eines Stands (leere ByteView: Stand ohne Abschnitt, leere Stage). Wirft std::runtime_error
    // bei kaputtem Aufbau; ein Aufrufer wendet erst an, wenn alles gelesen ist (wie Horses::read).
    static Stage read(ByteView body);
    void apply(Stage st) { state_ = std::move(st); }
    void reset() { state_ = Stage(); }

private:
    void on_event(const events::Event& e);
    void count(const AchievementDef& d, const events::Event& e);
    void note_sets(const events::Event& e);
    int64_t next_value(const AchievementDef& d, const events::Event& e, int64_t now) const;

    events::Bus& bus_;
    events::Bus::Id sub_ = 0;
    std::vector<AchievementDef> defs_;
    Stage state_;
    bool active_ = false;
    UnlockFn on_unlock_;
};

}  // namespace sacred::game
