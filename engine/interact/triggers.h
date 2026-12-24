#pragma once
// Auslöser der Skripte (Paket interact, docs/module-interact.md): Türen und andere Zellauslöser, Auslöseflächen
// der Höhlen- und Verlieseingänge und ihre Funktionen. Ohne Windows-Header.
//
// Herkunft (OpenSacred docs/re/netscript.md "Base triggers" und "Order traps", docs/re/movement.md "Which cells
// may be walked on", docs/re/containers.md "The triggers and the locks"; dort am Code der GOG-Exe gelesen, hier
// übernommen, kein Code):
//   - CreateTrigger (48): 01 Name, 28 Art, Marken 26 öffnet (Bit 0), 27 schließt, 2C schließt und sperrt
//     (Bit 15), 2D entsperrt. TriggerPatch (50): 01 Name, je 2A eine Zelle (x, y, Ebene); die Zelle gehört dann zu
//     diesem Auslöser und ist begehbar, solange er offen ist (0x636C10).
//   - SetTriggerState (49): ein neues Zustandswort aus den Marken (06/2C sperren und schließen, 07/2D entsperren,
//     0F/26 öffnen, 10/27 schließen, 0B das Wort selbst); mit 04 der Zustand des Gebäudes an dieser Zelle.
//   - SetObjState (2): am eigenen Auslöser (29) eines benannten Objekts 06 sperren, 07 entsperren, 0F öffnen,
//     10 schließen.
//   - SetBaseTrigger (4): Auslösefläche 01 von Ecke 0C (oder 04) bis 0D, ohne 0D eine Zelle; je Sektor eine Liste.
//     DelBaseTrigger (5): mit Namen allein aus allen Sektoren, mit Ecken aus dem Sektor der unteren Ecke und
//     seinen acht Nachbarn; der letzte Eintrag rückt an die frei gewordene Stelle.
//   - TriggerId (39): Funktionsindex 0B für den Auslösernamen 01 (Liste je Name).
//   - Betritt der Held laufend eine Zelle, läuft die Fläche dieser Zelle (die erste ihres Sektors, Ebenen 0 und 1
//     zählen als 0): jede Funktion ihrer Liste, ohne Liste OMO-1<Name>. Ein Teleport löst nichts aus.
// Vermutet: die Ebene einer TriggerPatch-Zelle zählt wie bei den Flächen (0 und 1 gleich), weil die Haustür in
// 50,40 im Original auf dem Boden und auf Stockwerk 1 als geschlossen gesehen wurde, das Skript aber nur Ebene 0
// patcht. Ein Auslöser ohne CreateTrigger (eigener Auslöser eines Objekts) beginnt geschlossen.
#include <bitset>
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "game/terrain.h"
#include "script/interpreter.h"

namespace sacred::interact {

struct InteractionSaver;  // Spielstand (interact_save.h)

struct ScriptTrigger {
    std::string name;
    uint8_t kind = 0;                  // 28
    uint16_t state = 0;                // Bit 0 offen, Bit 15 gesperrt
    bool created = false;              // durch CreateTrigger angelegt
    std::vector<game::CellPos> cells;  // TriggerPatch
    bool open() const { return (state & 1) != 0; }
    bool barred() const { return (state & 0x8000) != 0; }
};

struct TriggerBox {
    std::string name;
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // einschließlich, im Sektor beschnitten
    int layer = 0;                       // 0 für Boden und Stockwerk 1
};

struct TriggerStats {
    uint64_t created = 0, patched_cells = 0, state_changes = 0;
    uint64_t boxes = 0, boxes_removed = 0, bindings = 0;
    uint64_t fired = 0;  // Flächen, die beim Laufen ausgelöst haben
};

class TriggerSet final : public game::DoorQuery {
public:
    // Datensätze der Skripte. resolve löst Positionsoperanden auf (Interpreter::position).
    void create(const script::Record& r);
    void patch(const script::Record& r);
    // 49 mit Namen. Gibt false zurück, wenn der Datensatz eine Gebäudezelle (04) nennt; dann liefert
    // building_word den Zustand und cell die Zelle.
    bool set_state(const script::Record& r, uint16_t* building_word, game::CellPos* cell);
    void add_box(const std::string& name, const script::ScriptPosition& a, const script::ScriptPosition& b, bool has_b);
    void remove_boxes(const std::string& name, bool around, int cx, int cy);
    void bind(const std::string& name, int function);
    void clear_boxes() { boxes_.clear(); }  // ein Spielstand des Originals bringt alle Flächen mit

    // Auslöser nach Namen (ohne Rücksicht auf Groß- und Kleinschreibung); ensure legt einen geschlossenen an.
    ScriptTrigger* find(const std::string& name);
    const ScriptTrigger* find(const std::string& name) const;
    ScriptTrigger& ensure(const std::string& name);
    // Öffnen oder schließen; false, wenn gesperrt (öffnen) oder unbekannt.
    bool set_open(const std::string& name, bool open);
    void set_barred(const std::string& name, bool barred);

    // Fläche der Zelle (erste ihres Sektors), nullptr ohne.
    const TriggerBox* box_at(int cx, int cy, int floor) const;
    const std::vector<int>* functions(const std::string& name) const;
    // Auslöser einer Zelle aus TriggerPatch, nullptr ohne.
    const ScriptTrigger* cell_trigger(int cx, int cy, int floor) const;

    // game::DoorQuery
    int door_state(int cx, int cy, int floor) const override;

    size_t trigger_count() const { return triggers_.size(); }
    size_t box_count() const;
    const std::vector<ScriptTrigger>& triggers() const { return triggers_; }
    TriggerStats& stats() { return stats_; }
    const TriggerStats& stats() const { return stats_; }

private:
    friend struct InteractionSaver;
    static uint64_t cell_key(int cx, int cy, int floor);
    static int sector_key(int cx, int cy) { return (cy >> 6) * 128 + (cx >> 6); }
    static std::string lower(const std::string& s);

    std::vector<ScriptTrigger> triggers_;
    std::unordered_map<std::string, size_t> by_name_;  // kleingeschrieben
    // std::hash of a 64 bit key is byte-wise on 32 bit, and door_state is asked for every step of a path search.
    struct CellHash {
        size_t operator()(uint64_t k) const {
            const uint32_t h = uint32_t(k) * 2654435761u ^ uint32_t(k >> 32) * 2246822519u;
            return size_t(h ^ (h >> 16));
        }
    };
    std::unordered_map<uint64_t, size_t, CellHash> cells_;  // Zelle -> Auslöser
    std::bitset<65536> cell_filter_;                        // bit of every cell in cells_: most cells have no trigger
    std::map<int, std::vector<TriggerBox>> boxes_;          // Sektor -> Flächen in Reihenfolge
    std::unordered_map<std::string, std::vector<int>> bound_;  // kleingeschriebener Name -> Funktionen
    TriggerStats stats_;
};

}  // namespace sacred::interact
