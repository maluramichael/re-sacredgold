#pragma once
// Questzustand für das Questbuch (Paket interact, docs/module-interact.md): angenommene Quests in der
// Reihenfolge ihres Betretens, Titel und Logbuchzeilen (QuestBook 53), Kapitel (SetQuestInfo 87), Ende (erledigt
// oder verloren), das Ziel des Questkompasses (QuestKompassPos 63, QuestKompassObj 64) und die Liste der
// Hauptquest-Gegenstände. Ohne Windows-Header, ohne Fenster (das Fenster: engine/hud/quest_book.h).
//
// Herkunft: Questflags und Abschnitte führt der Interpreter (engine/script, OpenSacred docs/re/netscript.md
// "Quests"); QuestBook mit 0B Quest, 0B Art (0 Titel, 1 Zeile), 01 Textschlüssel (openheilig,
// docs/module-script.md); der Kompass zeigt auf eine Zelle (63: 0B x, 0B y oder 01 Ort) oder ein benanntes Objekt
// (64); das letzte 0B nennt die Quest (0x49A4B0, 0x49AC80). Einen Eintrag gibt es erst ab dem Betreten (0x46C160),
// vorher gehen Zeilen und Ziele verloren (0x4961C1), und er hält zehn Zeilen (0x496215). Die Schlüssel werden erst
// beim Zeigen über global.res aufgelöst (Spieltexte stehen nicht im Repo).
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
    int chapter = 0;  // Kapitel des Buchs 1 bis 7, 0 wie 1 (SetQuestInfo, 0x4A6F83)
    bool entered() const { return order >= 0; }
    // Hauptquest: Nummer unter 100, wie die Kompassnadel sie sucht. Die Exe unterscheidet nach der Art ihres
    // Eintrags (+0 gleich 3, 0x6B090F); wer die setzt, ist nicht gelesen.
    bool main_quest() const { return id > 0 && id < 100; }
};

// Eintrag der Liste der Hauptquest-Gegenstände (cInventoryEntry, 0x5D8280): Typ und Namensschlüssel (01 des
// Datensatzes, wie ein Textschlüssel aufgelöst), leer ohne.
struct QuestItem {
    int32_t type = 0;
    std::string key;
};

constexpr int kCompassRadius = 1200;  // default of a compass goal (0x49A4FC)

class QuestJournal {
public:
    static constexpr size_t kMaxLines = 10;  // slots of an entry (+0x28, 0x496215), repeats included
    void log(int32_t quest, int32_t kind, const std::string& key);
    void event(int32_t quest, script::QuestEvent ev);
    void compass_cell(int32_t quest, int x, int y, int radius);
    void compass_object(int32_t quest, const std::string& name);
    void set_chapter(int32_t quest, int chapter);
    // Aktive Hauptquest, der die Kompassnadel folgt (Skriptmanager +0x3A4): beim Betreten die neue (0x46C316), mit
    // ActivateQuest eine schon angenommene (0x48D930). false, wenn die Quest nicht im Buch steht. 0: die neueste.
    bool activate(int32_t quest);
    int32_t active_main() const { return active_main_; }
    // Je Typ nur der erste Eintrag (0x5D8402).
    void add_item(int32_t type, const std::string& key);
    const std::vector<QuestItem>& items() const { return items_; }
    void restore_items(const std::vector<QuestItem>& items) { items_ = items; }  // list of an original save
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
    QuestRecord* entry(int32_t quest);  // the entry of an entered quest, else nullptr
    std::vector<QuestRecord> quests_;
    std::vector<QuestItem> items_;
    int next_order_ = 0;
    int32_t active_main_ = 0;
};

}  // namespace sacred::interact
