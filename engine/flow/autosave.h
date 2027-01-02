#pragma once
// Auto-Save der Engine (modernes Extra, nie im Original-Modus): alle N Minuten aktiver Spielzeit in rotierende
// Plätze, im Kampf aufgeschoben. Nicht zu verwechseln mit der Option "AUTOSAVE" des Optionsfensters des Originals und
// dem NetScript-Befehl 121 AutoSave: die speichern an Speicherpunkten der Quests in den ersten freien Platz
// (docs/module-script.md) und bleiben, wie sie sind.
//
// Diese Klasse kennt weder Fenster noch Sitzung: sie bekommt je Bild einen Zustand (AutosaveFrame) und sagt, ob jetzt
// gespeichert werden soll. Das Schreiben bleibt bei der Spielstandschicht (save_store.h, app/save_play.h); die
// Rotation (pick_slot) ist eine reine Funktion über die Köpfe der vorhandenen Dateien.
//
// Plätze: ab GAME90.RSG gehört alles dem Auto-Save (kAutoSaveFirstSlot), der erste freie Platz für manuelle Stände
// (SaveStore::free_slot) bleibt darunter. Jeder Held rotiert über seine eigenen N (Vorgabe 3): zuerst 97 bis 99, dann
// 90 bis 96 und ab 100. Platz 0 (F9) und die manuellen Stände fasst er nie an.
#include <cstdint>
#include <string>
#include <vector>

#include "flow/save_store.h"

namespace sacred::game {
class GameSession;
}

namespace sacred::flow {

struct FoeSurvey;

constexpr double kAutosaveMaxFrame = 1.0;     // ein einzelnes Bild zählt höchstens so viel Spielzeit (ein Hänger nicht)
constexpr double kAutosaveCombatQuiet = 3.0;  // so lange muss der Kampf vorbei sein
constexpr double kAutosaveMaxWait = 180.0;  // länger wartet es nicht auf das Kampfende, dann wird trotzdem gespeichert
constexpr double kAutosaveRetry = 10.0;     // nach einem gescheiterten Schreiben

struct AutosaveConfig {
    bool on = false;
    double minutes = 5;  // Abstand in Minuten aktiver Spielzeit (sacred.ini: 1 bis 60, der Startschalter darf kürzer)
    int slots = 3;       // 1 bis kAutoSaveMaxSlots
    bool wait_combat = true;
};

// Wo die Sitzung läuft. Im Original-Modus, unter dem Autopiloten (Beweislauf), im Hintergrundmodus und als Gast im
// Mehrspieler speichert der Auto-Save nie.
struct AutosaveContext {
    bool original_mode = false;
    bool autopilot = false;
    bool background = false;
    bool multiplayer_guest = false;
    bool jumped = false;  // reached by the Teleporter tab: the player's slots stay
};

// Die Einstellung, soweit sie hier gilt: aus, wo der Auto-Save nie läuft.
AutosaveConfig effective_config(AutosaveConfig wanted, const AutosaveContext& where);

// Zustand eines Bildes.
struct AutosaveFrame {
    double dt = 0;
    bool active = false;     // sichtbares Spiel ohne Fenster, Menü, Karte, Film, Ladebild: zählt als Spielzeit
    bool in_combat = false;  // der Held kämpft oder wird angegriffen
    bool can_save = false;   // Sitzung geladen, Held lebt, kein Fenster, das Gegenstände hält, kein Wechsel anhängig
    bool save_now = false;   // Taste oder Menüzeile "Jetzt speichern"
};

enum class AutosaveWait : uint8_t { None, Combat, Busy };

class Autosave {
public:
    void configure(const AutosaveConfig& c);
    const AutosaveConfig& config() const { return cfg_; }
    // Je Bild; true: jetzt speichern. Danach saved() oder failed() melden.
    bool update(const AutosaveFrame& f);
    // Jede Speicherung der Sitzung (auch F9, ein manueller Stand, Befehl 121) setzt den Zeitgeber zurück.
    void saved();
    // Das Schreiben ist gescheitert: neuer Versuch nach kAutosaveRetry.
    void failed();
    // Neue Sitzung (neues Spiel, Laden, Hauptmenü).
    void reset();

    double seconds_left() const;
    AutosaveWait waiting() const { return wait_; }

    // The next slot of this hero. While the hero has fewer than count auto-saves: the first free slot (100 - count to
    // 99, then 90 up, then 100 up), else the hero's oldest, the lower one on a tie. heads: auto_save_heads. Other
    // heroes' files are only taken when no slot is left at all.
    static int pick_slot(const std::vector<SaveFileData>& heads, int count, const std::string& hero);
    // "Autosave 14:32" aus dem Zeitpunkt (Ortszeit).
    static std::string name_at(int64_t unix_time);

private:
    AutosaveConfig cfg_;
    double elapsed_ = 0;         // aktive Spielzeit seit der letzten Speicherung
    double waited_ = 0;          // aktive Zeit, seit der Abstand um ist
    double since_combat_ = 1e9;  // aktive Zeit seit dem letzten Kampfbild
    double retry_ = 0;
    bool due_ = false;
    AutosaveWait wait_ = AutosaveWait::None;
};

// Who an auto-save belongs to: the campaign, class and name in the head of the state.
std::string hero_key(uint32_t hero_class, bool underworld, const std::string& name);
// SaveStore::list with hero filled in for the auto-save slots (older auto-saves carry the same head).
std::vector<SaveFileData> auto_save_heads(const SaveStore& store);

// Kämpft der Held? Kampfhaltung (Schlag oder Anlauf, Kampfhaltung nach einem Treffer) oder ein Gegner, der beteiligt
// ist. Nicht FoeSurvey::threat: das gilt schon für jeden Feind im Umkreis und hielte den Auto-Save im Lager auf.
bool hero_in_combat(const game::GameSession& s, const FoeSurvey& foes);

}  // namespace sacred::flow
