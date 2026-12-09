#pragma once
// Auto-Save der Anwendung: verbindet die Zeitlogik (flow/autosave.h) mit der Sitzung und den Spielständen
// (save_play.h). Die Logik selbst kennt weder Fenster noch Sitzung; hier stehen nur die Bedingungen eines Bildes und
// der Aufruf des Speicherns. Gilt nie im Original-Modus, unter dem Autopiloten, im Hintergrundmodus und als Gast im
// Mehrspieler (flow::effective_config).
#include <string>

#include "flow/autosave.h"
#include "flow/fight_music.h"
#include "save_play.h"
#include "ui/settings.h"

namespace sacred {

// Was die Anwendung von diesem Bild weiß.
struct AutosaveScene {
    double dt = 0;
    bool running = false;    // Zustand Spielen (nicht Esc-Menü, Ladebild, Film)
    bool covered = false;    // Fenster mit Gegenständen, Weltkarte oder Questbuch offen
    bool menu_open = false;  // internes Menü offen: zählt nicht als Spielzeit, "Jetzt speichern" geht trotzdem
    bool loading = false;    // ein Stand wird gerade geladen
    flow::FoeSurvey foes;    // Kampflage um den Helden (flow::survey_foes, einmal je Bild)
};

class AutosavePlay {
public:
    // Einstellungen und Ort übernehmen; minutes_override > 0 (Startschalter -autosave-minutes) schaltet den Auto-Save
    // für diesen Lauf an und setzt den Abstand, ohne die Einstellung zu ändern.
    void configure(const UiSettings& s, const flow::AutosaveContext& where, double minutes_override);
    bool enabled() const { return logic_.config().on; }
    // "Jetzt speichern" (Taste oder Menüzeile): wirkt im nächsten Bild.
    void request_now() { now_ = true; }
    void reset();
    // Je Bild im Spiel. true: dieses Bild wurde gespeichert (Platz in last_slot).
    bool frame(const AutosaveScene& scene, SavePlay& saves, game::GameSession& s, interact::Interaction& in);
    int last_slot() const { return slot_; }
    // Zeile fürs Menü: "Auto-Save: zuletzt Platz 97, nächster in 120 s", oder dass er hier aus ist.
    std::string status(bool german) const;

private:
    flow::Autosave logic_;
    bool now_ = false;
    int slot_ = -1;
    unsigned seen_writes_ =
        0;  // SavePlay::writes beim letzten Bild: jede andere Speicherung setzt den Zeitgeber zurück
};

}  // namespace sacred
