#include "interact/original_quest_items.h"

#include <algorithm>
#include <cstdio>
#include <set>

#include "game/original_creatures.h"
#include "game/session.h"
#include "interact/interaction.h"
#include "script/interpreter.h"
#include "script/netscript.h"
#include "script/opcodes.h"
#include "script/script_tree.h"

namespace sacred::interact {
namespace {

bool is_record(const script::Record& r, const char* name) {
    return std::string(script::opcode_info(r.op).name) == name;
}

// "res:<number>" or "res:<name>" with this key. Other names have no key that can be computed.
bool names_key(const std::string& name, uint32_t key) {
    return name.size() > 4 && name.compare(1, 3, "es:") == 0 && game::same_name(name, key);
}

// A CreateObj that names its object.
struct NamedObject {
    std::string name;
    uint32_t type = 0;
    bool to_hero = false;  // 61 or 62 without 8E: straight into the list (0x4866D0)
    size_t function = 0;
};

std::vector<NamedObject> named_objects(const script::ScriptTree& tree) {
    std::vector<NamedObject> found;
    for (size_t i = 1; i < tree.vectoren().functions.size(); ++i)
        script::for_each_record(tree.function_code(int(i)), [&](const script::Record& r) {
            const script::Operand* name = r.find(0x01);
            const script::Operand* type = r.find(0x02);
            if (!name || !type || !is_record(r, "CreateObj")) return;
            const bool to_hero = (r.find(0x61) || r.find(0x62)) && !r.find(0x8E);
            found.push_back({name->s, uint32_t(type->v[0]), to_hero, i});
        });
    return found;
}

std::string script_name(const std::vector<NamedObject>& objects, uint32_t key) {
    for (const NamedObject& o : objects)
        if (key && names_key(o.name, key)) return o.name;
    return std::string();
}

// The function left a line in the quest book of the save, so it has run.
bool wrote_in_book(const script::ScriptTree& tree, size_t function, const OriginalQuestState& q) {
    bool wrote = false;
    script::for_each_record(tree.function_code(int(function)), [&](const script::Record& r) {
        const script::Operand* text = r.find(0x01);
        if (!text || !is_record(r, "QuestBook")) return;
        for (const OriginalQuestState::BookEntry& e : q.book)
            wrote = wrote || std::any_of(e.lines.begin(), e.lines.end(),
                                         [&](uint32_t line) { return names_key(text->s, line); });
    });
    return wrote;
}

// Items whose giving function has run although the list lacks them, each type once.
std::vector<NamedObject> lost_items(const script::ScriptTree& tree, const std::vector<NamedObject>& objects,
                                    const OriginalSave& save) {
    std::set<uint32_t> known;
    for (const HeroQuestItem& i : save.hero.data.backpack.quest_items) known.insert(i.type);
    std::vector<NamedObject> lost;
    for (const NamedObject& o : objects)
        if (o.to_hero && !known.count(o.type) && wrote_in_book(tree, o.function, save.quests)) {
            known.insert(o.type);
            lost.push_back(o);
        }
    return lost;
}

}  // namespace

void apply_quest_items(const game::GameSession& s, Interaction& in, const OriginalSave& save,
                       std::vector<std::string>& notes) {
    const std::vector<NamedObject> objects = named_objects(s.tree());
    const HeroTemplate& hero = save.hero.data;
    std::vector<QuestItem> list;
    for (const HeroQuestItem& i : hero.backpack.quest_items) {
        std::string key = script_name(objects, i.name_key);
        if (!key.empty()) {
            in.restore_held(key);
        } else if (i.name_key & 0x80000000u) {  // the hash of a name no script of this tree uses
            char text[16];
            std::snprintf(text, sizeof(text), "0x%08X", unsigned(i.name_key & 0x7FFFFFFFu));
            key = text;
        } else if (i.name_key) {
            key = "res:" + std::to_string(i.name_key);
        }
        list.push_back({int32_t(i.type), key});
    }
    in.restore_quest_items(list);
    // 3A also looks through the backpack (0x4988C1).
    for (const HeroItem& i : hero.items) {
        const std::string name = script_name(objects, i.name_key);
        if (!name.empty()) in.restore_held(name);
    }
    if (list.empty()) return;
    notes.push_back("Welt: " + std::to_string(list.size()) + " Hauptquest-Gegenstände");
    const bool blocked = std::any_of(hero.backpack.quest_items.begin(), hero.backpack.quest_items.end(),
                                     [](const HeroQuestItem& i) { return i.name_key == 0; });
    if (!blocked) return;
    for (const NamedObject& o : lost_items(s.tree(), objects, save))
        notes.push_back(
            "Quest item lost in the original (an entry without a name blocks its list): " + in.text(o.name) + " (" +
            o.name + ", type " + std::to_string(o.type) + ", " + s.tree().vectoren().functions[o.function].name + ")");
}

}  // namespace sacred::interact
