#pragma once
// Questzustand für das spätere Questbuch (Paket interact, docs/module-interact.md): angenommene Quests in der
// Reihenfolge ihres Betretens, Titel und Logbuchzeilen (QuestBook 53), Ende (erledigt oder verloren) und das
// Ziel des Questkompasses (QuestKompassPos 63, QuestKompassObj 64). Ohne Windows-Header, ohne Fenster.
//
// Herkunft: Questflags und Abschnitte führt der Interpreter (engine/script, OpenSacred docs/re/netscript.md
// "Quests"); QuestBook mit 0B Quest, 0B Art (0 Titel, 1 Zeile), 01 Textschlüssel (openheilig, docs/module-
// script.md); der Kompass zeigt auf eine Zelle (63: 0B x, 0B y, 0B Halbmesser) oder ein benanntes Objekt (64)
// der laufenden Quest (OpenSacred docs/re/netscript.md, Typen 63 und 64). Die Schlüssel werden erst beim Zeigen
// über global.res aufgelöst (Spieltexte stehen nicht im Repo).
#include <cstdint>
#include <string>
#include <vector>

#include "script/interpreter.h"

namespace sacred::interact {

struct InteractionSaver;  // Spielstand (interact_save.h)

enum class QuestState : uint8_t { Open, Finished, Lost };

struct QuestGoal {
    bool cell = false;  // Kompass auf eine Zelle
    int x = 0, y = 0, radius = 0;
    std::string object;  // Kompass auf ein benanntes Objekt (Kreatur), leer ohne
};

struct QuestRecord {
    int32_t id = 0;
    int order = 0;  // Reihenfolge des Betretens (0, 1, 2 ...), -1 noch nicht betreten
    QuestState state = QuestState::Open;
    std::string title_key;               // QuestBook Art 0
    std::vector<std::string> line_keys;  // QuestBook Art 1 in Reihenfolge
    QuestGoal goal;
    bool entered() const { return order >= 0; }
};

class QuestJournal {
public:
    void log(int32_t quest, int32_t kind, const std::string& key);
    void event(int32_t quest, script::QuestEvent ev);
    void compass_cell(int32_t quest, int x, int y, int radius);
    void compass_object(int32_t quest, const std::string& name);
    // Spielstand des Originals: genau diese Quests sind angenommen, in dieser Reihenfolge, mit Zustand, Titel, Zeilen
    // und Ziel (order wird neu vergeben). Nur eingerichtete Quests der Sitzung bleiben daneben stehen.
    void restore_accepted(const std::vector<QuestRecord>& accepted);

    // Alle bekannten Quests (auch nur eingerichtete mit Logbuchzeilen), in der Reihenfolge des ersten Auftretens.
    const std::vector<QuestRecord>& all() const { return quests_; }
    // Angenommene (betretene) Quests in der Reihenfolge des Betretens, offene und beendete.
    std::vector<const QuestRecord*> accepted() const;
    const QuestRecord* find(int32_t quest) const;
    size_t open_count() const;

private:
    friend struct InteractionSaver;
    QuestRecord& get(int32_t quest);
    std::vector<QuestRecord> quests_;
    int next_order_ = 0;
};

}  // namespace sacred::interact
