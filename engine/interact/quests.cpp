#include "interact/quests.h"

#include <algorithm>

namespace sacred::interact {

QuestRecord& QuestJournal::get(int32_t quest) {
    for (QuestRecord& q : quests_)
        if (q.id == quest) return q;
    QuestRecord q;
    q.id = quest;
    q.order = -1;
    quests_.push_back(q);
    return quests_.back();
}

void QuestJournal::log(int32_t quest, int32_t kind, const std::string& key) {
    if (quest <= 0) return;
    QuestRecord& q = get(quest);
    if (kind == 0)
        q.title_key = key;
    else
        q.line_keys.push_back(key);
}

void QuestJournal::event(int32_t quest, script::QuestEvent ev) {
    if (quest <= 0) return;
    QuestRecord& q = get(quest);
    switch (ev) {
        case script::QuestEvent::Entered:
            if (q.order < 0) q.order = next_order_++;
            q.state = QuestState::Open;
            break;
        case script::QuestEvent::Finished:
            q.state = QuestState::Finished;
            break;
        case script::QuestEvent::Lost:
            q.state = QuestState::Lost;
            break;
        case script::QuestEvent::Untriggered:
            // UnTriggerQuest nimmt das Betreten und den Logeintrag zurück (docs/module-script.md, Typ 77).
            q.order = -1;
            q.state = QuestState::Open;
            q.line_keys.clear();
            break;
    }
}

void QuestJournal::compass_cell(int32_t quest, int x, int y, int radius) {
    if (quest <= 0) return;
    QuestRecord& q = get(quest);
    q.goal = QuestGoal();
    q.goal.cell = true;
    q.goal.x = x;
    q.goal.y = y;
    q.goal.radius = radius;
}

void QuestJournal::compass_object(int32_t quest, const std::string& name) {
    if (quest <= 0) return;
    QuestRecord& q = get(quest);
    q.goal = QuestGoal();
    q.goal.object = name;
}

void QuestJournal::restore_accepted(const std::vector<QuestRecord>& accepted) {
    for (QuestRecord& q : quests_) q.order = -1;
    next_order_ = 0;
    for (const QuestRecord& from : accepted) {
        if (from.id <= 0) continue;
        QuestRecord& q = get(from.id);
        const QuestGoal before = q.goal;
        q = from;
        q.order = next_order_++;
        // Ziel auf eine Kreatur (cell false, x und y ihre Zelle beim Speichern): die Sitzung kennt sie beim Namen.
        if (!from.goal.cell) {
            if (!before.object.empty())
                q.goal = before;
            else
                q.goal.cell = from.goal.x > 0 && from.goal.y > 0;
        }
    }
}

std::vector<const QuestRecord*> QuestJournal::accepted() const {
    std::vector<const QuestRecord*> r;
    for (const QuestRecord& q : quests_)
        if (q.entered()) r.push_back(&q);
    std::sort(r.begin(), r.end(), [](const QuestRecord* a, const QuestRecord* b) { return a->order < b->order; });
    return r;
}

const QuestRecord* QuestJournal::find(int32_t quest) const {
    for (const QuestRecord& q : quests_)
        if (q.id == quest) return &q;
    return nullptr;
}

size_t QuestJournal::open_count() const {
    size_t n = 0;
    for (const QuestRecord& q : quests_)
        if (q.entered() && q.state == QuestState::Open) ++n;
    return n;
}

}  // namespace sacred::interact
