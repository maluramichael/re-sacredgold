#include "game/original_export.h"

#include "platform/os.h"

#include <algorithm>
#include <ctime>

#include "game/hero_character.h"
#include "game/session.h"
#include "script/interpreter.h"
#include "script/script_tree.h"

namespace sacred::game {

namespace {

// Passen Quest- und Funktionstabelle des Grundstands zum Skriptbaum der Sitzung? Dieselbe Prüfung wie beim Laden
// (original_load.cpp): Questflags und erledigte Funktionen stehen im Stand nach Index, bei einem anderen Baum (Mods)
// landeten sie sonst in fremden Quests.
bool tables_match(const GameSession& s, const OriginalQuestState& q) {
    const script::Vectoren& v = s.tree().vectoren();
    const script::Interpreter& in = s.interpreter();
    if (!q.valid || q.function_count != in.function_count() || q.quests.size() != in.quest_count()) return false;
    for (size_t i = 0; i < q.quests.size(); ++i)
        if (v.quests[i].id != q.quests[i].id) return false;
    for (const OriginalQuestState::Done& d : q.done)
        if (d.index >= v.functions.size() || !script::iequals(v.functions[d.index].name, d.name)) return false;
    return true;
}

OriginalSaveEdit::Inventory inventory_edit(const HeroInventory& hero, const HeroContainer& original_backpack) {
    OriginalSaveEdit::Inventory edit;
    const InventorySnapshot snapshot = hero.snapshot();
    edit.backpack = original_backpack;
    edit.backpack.cells.clear();
    for (const InventorySnapshot::Placed& placed : snapshot.backpack) {
        edit.items.push_back(
            {placed.item.type, placed.item.id, placed.item.name_key, placed.item.socketed, placed.item.values});
        edit.backpack.cells.push_back({uint32_t(placed.y * edit.backpack.width() + placed.x), placed.item.id,
                                       placed.item.size.width, placed.item.size.height, placed.item.type});
    }
    for (const InventorySnapshot::Worn& worn : snapshot.worn) {
        if (worn.slot < 0 || size_t(worn.slot) >= edit.worn.size()) continue;
        edit.items.push_back({worn.item.type, worn.item.id, worn.item.name_key, worn.item.socketed, worn.item.values});
        edit.worn[size_t(worn.slot)] = worn.item.id;
    }
    if (snapshot.has_held) {
        edit.items.push_back({snapshot.held.type, snapshot.held.id, snapshot.held.name_key, snapshot.held.socketed,
                              snapshot.held.values});
        edit.held = snapshot.held.id;
    }
    return edit;
}

}  // namespace

OriginalSaveEdit make_original_edit(const GameSession& s, ByteView base, const std::string& name, int64_t unix_time,
                                    const Image& picture, std::vector<std::string>* notes) {
    const OriginalSave parsed = read_original_save(base);
    OriginalSaveEdit e;
    e.name = name;
    e.picture = picture;

    const time_t tt = time_t(unix_time);
    tm lt = {};
    localtime_s(&lt, &tt);
    e.written = OriginalSaveDate{lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday, lt.tm_hour, lt.tm_min, lt.tm_sec};

    // Uhr: die Sitzung beginnt um 08:00 und zählt 24 Spielsekunden je Sekunde (wie original_load.cpp); Tag, Monat und
    // Jahr bleiben die des Grundstands.
    OriginalGameDate cal = parsed.info.calendar;
    const int64_t minutes = (480 + int64_t(s.time() * 24.0 / 60.0)) % 1440;
    cal.hour = int(minutes / 60);
    cal.minute = int(minutes % 60);
    e.calendar = cal;

    const Hero& h = s.game().hero();
    e.hero.x = h.x;
    e.hero.y = h.y;
    e.hero.floor = h.floor;
    e.hero.dir_x = h.dir_x;
    e.hero.dir_y = h.dir_y;
    if (const SectorKey* k = s.store().archive().find(h.cell_x() >> 6, h.cell_y() >> 6)) {
        e.hero.sector = k->id;
        // Die Datei führt die Welt der Sektoren um den Helden des Grundstands (Flag 0x800). Steht er jetzt woanders,
        // passen deren Kreaturen nicht zu seiner Lage (die Flags werden nicht verschoben).
        const std::vector<uint32_t>& active = parsed.world.active_sectors;
        if (notes && parsed.world.valid && std::find(active.begin(), active.end(), k->id) == active.end())
            notes->push_back("Held steht außerhalb der Sektoren des Grundstands: die Welt der Datei passt nicht dazu");
    }

    if (s.has_character()) {
        const HeroCharacter& c = s.character();
        e.hero.health = c.health();
        e.hero.max_health = c.max_health();
        e.hero.level = c.level();
        e.hero.experience = c.experience();
        e.hero.gold = c.inventory().gold();
        e.hero.attribute_points = c.attribute_points();
        e.hero.skill_points = c.skill_points();
        e.hero.skills_to_learn = c.skills_to_learn();
        std::array<uint8_t, 6> spent{};
        for (size_t i = 0; i < spent.size(); ++i) spent[i] = uint8_t(std::clamp(c.sheet().stats.spent[i], 0, 255));
        e.hero.attribute_spent = spent;
        e.hero.combos = c.combos();

        e.inventory = inventory_edit(c.inventory(), parsed.hero.data.backpack);
    }

    for (const script::ScriptVariable& v : s.interpreter().variables()) e.variables[v.name] = v.value;
    if (tables_match(s, parsed.quests)) {
        const script::Interpreter::StateSnapshot snap = s.interpreter().snapshot();
        for (size_t i = 0; i < snap.quest_flags.size(); ++i)
            e.quest_flags.push_back({uint32_t(i), snap.quest_flags[i]});
        for (size_t i = 0; i < snap.done.size(); ++i)
            if (snap.done[i]) e.functions_done.push_back(uint32_t(i));
    } else if (notes) {
        notes->push_back("Questflags und erledigte Funktionen nicht geschrieben: Tabellen passen nicht zum Skriptbaum");
    }

    // Aufgedeckte Karte nach Sektorkennung (die Engine führt sie nach Rasterstelle, y * 100 + x).
    for (const auto& [key, sector] : s.explored().sectors()) {
        const SectorKey* k = s.store().archive().find(key % 100, key / 100);
        if (!k) continue;
        OriginalSectorMap m;
        m.id = k->id;
        m.entered = sector.entered;
        m.bits = sector.bits;
        e.maps.push_back(m);
    }
    return e;
}

}  // namespace sacred::game
