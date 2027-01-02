#include "interact/original_world.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <set>

#include "game/original_creatures.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "interact/interaction.h"
#include "interact/original_quest_items.h"
#include "script/interpreter.h"
#include "script/netscript.h"
#include "script/opcodes.h"
#include "script/script_tree.h"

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

// Die Auslöseflächen des Stands ersetzen die der Sitzung: darin steckt, was Skripte nach dem Start gesetzt und
// entfernt haben (etwa die Teleporter einer aufgehobenen Rune).
void apply_boxes(Interaction& in, const OriginalWorld& w) {
    if (w.boxes.empty()) return;
    in.triggers().clear_boxes();
    for (const OriginalBox& b : w.boxes) {
        script::ScriptPosition from, to;
        from.valid = to.valid = true;
        from.x = b.x0, from.y = b.y0, from.layer = b.layer;
        to.x = b.x1, to.y = b.y1, to.layer = b.layer;
        in.triggers().add_box(b.name, from, to, true);
    }
}

// Skriptgegenstände der frischen Sitzung und ihre Gegenstücke im Stand: gleicher Typ, die nächsten Paare zuerst,
// höchstens eine Sektorbreite auseinander (ein DefPos mit Umkreis würfelt die Zelle auf jeder Seite neu). Was keins
// hat, ist im Original aufgehoben und geht. Bringt der Stand nicht alles zurück, was seine Funktion 41 tut
// (take_restored), bleibt es liegen: erneutes Aufheben holt es nach. Liefert die Kennungen der Gegenstücke.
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
        if (have.scripted && !mine.count(have.object) && take_restored(s.tree(), have.take))
            gone.push_back(have.object);
    for (const uint32_t id : gone) in.restore_picked(id);
    taken = gone.size();
    return theirs;
}

// Ein Gegenstand, den erst eine Funktion in die Welt gelegt hat, liegt in der frischen Sitzung nicht. Seine
// Funktion 41 steht im Datensatz CreateObj mit demselben Namen und Typ.
struct ScriptSource {
    std::string name, take;
    bool quest = false;
};

ScriptSource script_source(const game::GameSession& s, uint32_t type, uint32_t name_key) {
    ScriptSource found;
    for (int i = 1; name_key && found.take.empty() && i < int(s.interpreter().function_count()); ++i)
        script::for_each_record(s.tree().function_code(i), [&](const script::Record& r) {
            const script::Operand* take = r.find(0x41);
            const script::Operand* name = r.find(0x01);
            const script::Operand* kind = r.find(0x02);
            if (!take || !name || !kind || uint32_t(kind->v[0]) != type) return;
            if (std::string(script::opcode_info(r.op).name) != "CreateObj") return;
            if (name->s.size() > 4 && name->s.compare(1, 3, "es:") == 0 && game::same_name(name->s, name_key))
                found = {name->s, take->s, r.find(0x8E) != nullptr};
        });
    return found;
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
        r.chapter = e.chapter;
        accepted.push_back(std::move(r));
    }
    in.restore_journal(accepted);
    notes.push_back("Welt: " + std::to_string(accepted.size()) + " Einträge im Questbuch");
}

}  // namespace

bool take_restored(const script::ScriptTree& tree, const std::string& function, int depth) {
    const int index = function.empty() ? 0 : tree.vectoren().find_function(function.c_str());
    if (index <= 0) return true;
    if (depth > 8) return false;
    // Variablen, Questbuch, Kompass, Zeichen und Auslöseflächen kommen aus dem Stand, Meldung und Ton sind
    // flüchtig. Alles übrige (Kreaturen, Behälter, Türen, Auslöser, Quests) gilt als nicht zurückgebracht.
    static const std::set<std::string> kept = {"NOP",           "QuestBook", "QuestKompassObj", "QuestKompassPos",
                                               "SetIcon",       "PlaySound", "InfoPlayer",      "SetBaseTrigger",
                                               "DelBaseTrigger"};
    bool all = true;
    script::for_each_record(tree.function_code(index), [&](const script::Record& r) {
        const script::OpcodeInfo& info = script::opcode_info(r.op);
        if (info.handling == script::Handling::Flow || info.handling == script::Handling::Variable) return;
        if (info.handling == script::Handling::Call) {
            const script::Operand* n = r.find(0x01);
            all = all && n && take_restored(tree, n->s, depth + 1);
        } else if (!kept.count(info.name)) {
            all = false;
        }
    });
    return all;
}

void apply_original_world(game::GameSession& s, Interaction& in, const OriginalSave& save,
                          std::vector<std::string>& notes) {
    if (!s.loaded()) return;
    apply_book(s, in, save.quests, notes);
    apply_quest_items(s, in, save, notes);
    const OriginalWorld& w = save.world;
    if (!w.valid) return;
    size_t emptied = 0;
    for (const OriginalObject& o : w.containers) {
        if (!(o.flags & kOriginalContainerEmptied) || o.type == kTownStash) continue;
        in.restore_emptied(int32_t(o.type), game::unit_to_cell(o.x), game::unit_to_cell(o.y), o.floor);
        ++emptied;
    }
    apply_boxes(in, w);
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
        const ScriptSource from = script_source(s, g.item.type, g.object.name_key);
        if (from.take.empty())
            in.restore_ground_item(li, g.object.x, g.object.y, g.object.floor);
        else
            in.restore_ground_item(li, g.object.x, g.object.y, g.object.floor, from.name, from.take, from.quest);
        ++ground;
    }
    notes.push_back("Welt: " + std::to_string(emptied) + " geleerte Behälter, " + std::to_string(ground) +
                    " Gegenstände am Boden, " + std::to_string(doors) + " Auslöser umgestellt, " +
                    std::to_string(taken) + " Skriptgegenstände schon aufgehoben");
}

}  // namespace sacred::interact
