#include "interact/original_world.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <set>

#include "game/session.h"
#include "gamedata/gamedata.h"
#include "interact/interaction.h"
#include "script/interpreter.h"

namespace sacred::interact {
namespace {

// Stadttruhe: ihr Merker +0x14 Bit 0x4000 steht nur, solange ihr Fenster offen ist (0x6ACD80 nimmt ihn zurück).
constexpr uint32_t kTownStash = 5200;

// Türen und Behälter, deren Auslöser im Stand anders steht als in der Sitzung. Das Original nummeriert seine
// Auslöser, die Engine kennt Namen: die Brücke ist das Objekt, gefunden über Typ und Zelle.
size_t apply_doors(game::GameSession& s, Interaction& in, const OriginalWorld& w) {
    size_t changed = 0;
    for (const std::vector<OriginalObject>* list : {&w.doors, &w.containers})
        for (const OriginalObject& d : *list) {
            if (!d.trigger || d.trigger >= w.trigger_states.size()) continue;
            const uint16_t state = w.trigger_states[d.trigger] & 0x8001u;
            const int cx = game::unit_to_cell(d.x), cy = game::unit_to_cell(d.y);
            for (game::WorldObject& o : s.population().objects()) {
                if (o.gone || o.type != int32_t(d.type) || o.cx != cx || o.cy != cy || o.floor != d.floor ||
                    o.trigger.empty())
                    continue;
                ScriptTrigger& t = in.triggers().ensure(o.trigger);
                if ((t.state & 0x8001u) == state) continue;
                t.state = uint16_t((t.state & ~0x8001u) | state);
                if (!(state & 1u)) o.pose = 0;  // zu: Ruhelage
                ++changed;
            }
        }
    return changed;
}

// Skriptgegenstände der frischen Sitzung und ihre Gegenstücke im Stand: gleicher Typ, die nächsten Paare zuerst,
// höchstens eine Sektorbreite auseinander (ein DefPos mit Umkreis würfelt die Zelle auf jeder Seite neu). Was keins
// hat, ist im Original aufgehoben und geht. Mit einer Funktion 41 bleibt es liegen: was sie baut (Tore), bringt der
// Stand nicht zurück, erneutes Aufheben schon. Liefert die Kennungen der vergebenen Gegenstücke.
std::set<uint32_t> match_scripted(game::GameSession& s, Interaction& in, const OriginalWorld& w, size_t& taken) {
    struct Pair {
        int distance;
        uint32_t mine, theirs;
    };
    std::vector<Pair> pairs;
    for (const GroundItem& have : in.ground_items()) {
        if (!have.scripted) continue;
        for (const game::WorldObject& o : s.population().objects()) {
            if (o.id != have.object) continue;
            for (const OriginalObject& t : w.lying) {
                const int d =
                    std::max(std::abs(o.cx - game::unit_to_cell(t.x)), std::abs(o.cy - game::unit_to_cell(t.y)));
                if (t.type == have.item.type && d <= 64) pairs.push_back({d, have.object, t.id});
            }
        }
    }
    std::sort(pairs.begin(), pairs.end(), [](const Pair& a, const Pair& b) { return a.distance < b.distance; });
    std::set<uint32_t> mine, theirs;
    for (const Pair& p : pairs) {
        if (mine.count(p.mine) || theirs.count(p.theirs)) continue;
        mine.insert(p.mine);
        theirs.insert(p.theirs);
    }
    std::vector<uint32_t> gone;
    for (const GroundItem& have : in.ground_items())
        if (have.scripted && have.take.empty() && !mine.count(have.object)) gone.push_back(have.object);
    for (const uint32_t id : gone) in.restore_picked(id);
    taken = gone.size();
    return theirs;
}

// Questbuch und Kompass, dazu die Bilder über den Kreaturen mit Dialog.
void apply_book(game::GameSession& s, Interaction& in, const OriginalQuestState& q, std::vector<std::string>& notes) {
    if (!q.valid) return;
    for (const OriginalQuestState::Dialog& d : q.dialogs) in.restore_icon(d.name, d.image);
    if (!q.book_valid || q.quests.size() != s.interpreter().quest_count()) return;
    auto key = [](uint32_t id) {
        char text[16];
        std::snprintf(text, sizeof(text), "0x%08X", unsigned(id));
        return std::string(text);
    };
    std::vector<QuestRecord> accepted;
    for (const OriginalQuestState::BookEntry& e : q.book) {
        QuestRecord r;
        r.id = e.quest;
        r.state = e.state == 100 ? QuestState::Finished : e.state == 101 ? QuestState::Lost : QuestState::Open;
        if (e.title) r.title_key = key(e.title);
        for (const uint32_t line : e.lines) r.line_keys.push_back(key(line));
        r.goal.cell = !e.on_object && e.x > 0 && e.y > 0;
        r.goal.x = e.x;
        r.goal.y = e.y;
        r.goal.radius = e.radius;
        accepted.push_back(std::move(r));
    }
    in.restore_journal(accepted);
    notes.push_back("Welt: " + std::to_string(accepted.size()) + " Einträge im Questbuch");
}

}  // namespace

void apply_original_world(game::GameSession& s, Interaction& in, const OriginalSave& save,
                          std::vector<std::string>& notes) {
    if (!s.loaded()) return;
    apply_book(s, in, save.quests, notes);
    const OriginalWorld& w = save.world;
    if (!w.valid) return;
    size_t emptied = 0;
    for (const OriginalObject& o : w.containers) {
        if (!(o.flags & kOriginalContainerEmptied) || o.type == kTownStash) continue;
        in.restore_emptied(int32_t(o.type), game::unit_to_cell(o.x), game::unit_to_cell(o.y), o.floor);
        ++emptied;
    }
    const size_t doors = apply_doors(s, in, w);
    in.sync_poses();
    const ItemTable& items = s.data().items;
    size_t ground = 0, taken = 0;
    const std::set<uint32_t> there = match_scripted(s, in, w, taken);
    for (const OriginalGroundItem& g : w.ground) {
        if (g.item.type >= items.size() || !s.types().get(int32_t(g.item.type)).used) continue;
        LootItem li;
        li.type = g.item.type;
        li.category = items[g.item.type].category();
        li.gold = is_gold_type(g.item.type) ? int(std::min<uint32_t>(g.item.values.price, 0x7FFFFFFFu)) : 0;
        li.level = g.item.values.level;
        li.values = g.item.values;
        li.name_key = g.item.name_key;
        li.socketed = g.item.socketed;
        if (there.count(g.object.id)) continue;  // das hat schon ein Skript der frischen Sitzung hingelegt
        in.restore_ground_item(li, g.object.x, g.object.y, g.object.floor);
        ++ground;
    }
    notes.push_back("Welt: " + std::to_string(emptied) + " geleerte Behälter, " + std::to_string(ground) +
                    " Gegenstände am Boden, " + std::to_string(doors) + " Auslöser umgestellt, " +
                    std::to_string(taken) + " Skriptgegenstände schon aufgehoben");
}

}  // namespace sacred::interact
