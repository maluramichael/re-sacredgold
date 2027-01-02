// Die Welt aus Spielständen des Originals (gamedata/original_save.h OriginalWorld, game/original_load.h,
// interact/original_world.h). Mit den Ständen unter <spiel>/../oracle/saves (oder SACRED_ORACLE/saves; nie
// eingecheckt, ohne sie übersprungen). Was in ihnen geschehen ist, steht in docs/module-savegame.md "Die Teststände"
// und tools/oracle/scenarios/save-world.txt.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "game/hero_character.h"
#include "game/original_load.h"
#include "game/session.h"
#include "gamedata/original_save.h"
#include "gamedata/text.h"
#include "hud/hero_item_sink.h"
#include "interact/interact_save.h"
#include "interact/interaction.h"
#include "interact/original_world.h"
#include "oracle_path.h"
#include "script/script_tree.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::string world_save(const std::string& game_dir, const char* file) {
    return path_join(sacred::test::oracle_saves_dir(game_dir), file);
}

// The save with these entries in the hero's list of quest items, as the original writes it (0x5DDA30): the section
// grows and the ones behind it move.
std::vector<uint8_t> with_quest_items(std::vector<uint8_t> file, const std::vector<HeroQuestItem>& items) {
    constexpr uint32_t kContainers = 0x8D;
    constexpr size_t kDirectory = 0x100, kList = 4 + 4448 + 4 + 4436;  // container 1, its count
    const auto get = [&file](size_t at) { return ByteView(file.data(), file.size()).read<uint32_t>(at); };
    size_t entry = kDirectory;
    while (get(entry) != kContainers) entry += 12;
    const auto put = [&file](size_t at, uint32_t v) { std::memcpy(file.data() + at, &v, 4); };
    std::vector<uint8_t> list(8 * items.size());
    std::memcpy(list.data(), items.data(), list.size());
    const uint32_t start = get(entry + 4), grown = uint32_t(list.size());
    put(start + kList, uint32_t(items.size()));
    put(entry + 8, get(entry + 8) + grown);
    for (size_t other = kDirectory; other + 12 <= 0x400; other += 12)  // with empty places between
        if (get(other + 4) > start) put(other + 4, get(other + 4) + grown);
    file.insert(file.begin() + std::ptrdiff_t(start + kList + 4), list.begin(), list.end());
    return file;
}

// Sitzung mit Interaktion, auf die ein Stand angewendet ist, wie in app/save_play.
struct Loaded {
    std::unique_ptr<game::GameSession> s;
    std::unique_ptr<interact::Interaction> in;
    OriginalSave save;
    std::vector<std::string> notes;
    explicit operator bool() const { return s != nullptr; }
};

Loaded load_data(const Vfs& vfs, const char* file, const std::vector<uint8_t>& data, void (*edit)(OriginalSave&)) {
    Loaded l;
    l.save = read_original_save(ByteView(data.data(), data.size()));
    if (edit) edit(l.save);
    game::SessionConfig cfg;
    cfg.hero.hero_class = l.save.info.hero_class;
    cfg.hero.name = l.save.info.summary.name;
    l.s = std::make_unique<game::GameSession>(vfs, cfg);
    l.in = std::make_unique<interact::Interaction>(*l.s);
    l.s->load_all();
    std::string error;
    check(game::apply_original_save(*l.s, l.save, l.notes, &error), std::string(file) + " angewendet: " + error);
    interact::drop_pending(*l.in);
    interact::apply_original_world(*l.s, *l.in, l.save, l.notes);
    for (const std::string& n : l.notes) std::printf("     %s: %s\n", file, n.c_str());
    return l;
}

Loaded load(const Vfs& vfs, const std::string& game_dir, const char* file, void (*edit)(OriginalSave&) = nullptr) {
    const std::string path = world_save(game_dir, file);
    if (file_exists(path)) return load_data(vfs, file, read_file(path), edit);
    std::printf("     übersprungen, Spielstand fehlt: %s\n", path.c_str());
    return Loaded();
}

const game::WorldObject* object_at(const game::GameSession& s, int32_t type, int cx, int cy) {
    for (const game::WorldObject& o : s.population().objects())
        if (!o.gone && o.type == type && o.cx == cx && o.cy == cy) return &o;
    return nullptr;
}

size_t count_creatures(const game::GameSession& s, game::Origin origin, int32_t type = -1) {
    size_t n = 0;
    for (const game::Creature& c : s.population().creatures())
        n += !c.gone && c.origin == origin && (type < 0 || c.type == type);
    return n;
}

// Am Boden ohne das, was die Skripte der frischen Sitzung selbst hingelegt haben.
size_t loose(const interact::Interaction& in) {
    size_t n = 0;
    for (const interact::GroundItem& g : in.ground_items()) n += !g.scripted;
    return n;
}

// Lebende Kreatur dieses Typs nahe der Zelle, nullptr ohne.
const game::Creature* creature_near(const game::GameSession& s, int32_t type, int cx, int cy, int radius = 1) {
    for (const game::Creature& c : s.population().creatures())
        if (!c.gone && c.type == type && std::abs(c.cell_x() - cx) <= radius && std::abs(c.cell_y() - cy) <= radius)
            return &c;
    return nullptr;
}

}  // namespace

SACRED_TEST_DATA(original_world_ground) {
    Vfs vfs(game_dir, "");
    auto lies = [](const Loaded& l, uint32_t type) -> const interact::GroundItem* {
        for (const interact::GroundItem& g : l.in->ground_items())
            if (g.item.type == type) return &g;
        return nullptr;
    };
    {
        const Loaded l = load(vfs, game_dir, "GAME01.PAK");
        if (l) check(loose(*l.in) == 0, "am Spielbeginn liegt nichts");
    }
    {
        // Truhe geöffnet, nichts aufgehoben: Flügel und Rune.
        const Loaded l = load(vfs, game_dir, "GAME00-boden.PAK");
        if (!l) return;
        const interact::GroundItem* wings = lies(l, 2149);
        check(loose(*l.in) == 2 && wings && lies(l, 5394), "Flügel und Rune am Boden");
        if (!wings) return;
        const uint32_t object = wings->object;
        hud::HeroItemSink sink(*l.s);
        l.in->set_sink(&sink);
        check(l.in->use_now(object), "Flügel aufgehoben");
        bool named = false;
        for (const auto& [id, i] : l.s->character().inventory().items())
            named = named || (i.type == 2149 && i.name_key == 0x9797AEA0u);
        check(named, "mit ihrem Namen");
        l.in->set_sink(nullptr);
    }
    // Trank abgelegt, Fass geöffnet: ein Goldhaufen mit 52, wie das Original nach dem Aufheben zeigte.
    const Loaded l = load(vfs, game_dir, "GAME00-gold.PAK");
    if (!l) return;
    const interact::GroundItem* pile = lies(l, 5132);
    check(loose(*l.in) == 3 && lies(l, 5171) && lies(l, 5394), "Trank, Rune und Gold");
    check(pile && pile->item.gold == 52, "52 Gold");
    if (!pile) return;
    // Im eigenen Format gespeichert und geladen bleibt es liegen.
    const std::vector<uint8_t> own = interact::save_game(*l.s, *l.in);
    std::string error;
    check(interact::load_game(*l.s, *l.in, ByteView(own.data(), own.size()), &error), "eigener Stand: " + error);
    check(loose(*l.in) == 3 && interact::save_game(*l.s, *l.in) == own, "Byte für Byte derselbe");
}

SACRED_TEST_DATA(original_world_doors) {
    Vfs vfs(game_dir, "");
    auto door_open = [](const Loaded& l) {
        const game::WorldObject* door = object_at(*l.s, 5672, 3257, 2578);
        if (!door) return -1;
        const interact::ScriptTrigger* t = l.in->triggers().find(door->trigger);
        return t && t->open() ? (door->pose == 170 ? 1 : -1) : (door->pose == 0 ? 0 : -1);
    };
    {
        const Loaded l = load(vfs, game_dir, "GAME00-gold.PAK");
        if (!l) return;
        check(door_open(l) == 0, "Haustür vorher zu");
    }
    const Loaded l = load(vfs, game_dir, "GAME00-tuer.PAK");
    if (!l) return;
    check(door_open(l) == 1, "Haustür offen wie im Stand");
}

SACRED_TEST_DATA(original_world_quest_book) {
    Vfs vfs(game_dir, "");
    auto entry = [](const Loaded& l, int32_t id) -> const interact::QuestRecord* {
        const interact::QuestRecord* q = l.in->journal().find(id);
        return q && q->entered() ? q : nullptr;
    };
    // Dialoge der Kreaturen des Startskripts in einer frischen Sitzung.
    std::map<uint32_t, std::string> fresh;
    {
        game::SessionConfig cfg;
        cfg.hero.hero_class = 1;
        auto s = std::make_unique<game::GameSession>(vfs, cfg);
        auto in = std::make_unique<interact::Interaction>(*s);
        s->load_all();
        for (const game::Creature& c : s->population().creatures())
            if (c.origin == game::Origin::Start) fresh[c.id] = c.dialog_name;
    }
    {
        const Loaded l = load(vfs, game_dir, "GAME01.PAK");
        if (!l) return;
        size_t changed = 0;
        for (const game::Creature& c : l.s->population().creatures())
            if (c.origin == game::Origin::Start && fresh[c.id] != c.dialog_name) ++changed;
        check(changed == 0, "am Spielbeginn führt jede Kreatur ihren Dialog: " + std::to_string(changed) + " anders");
        const interact::QuestRecord* first = entry(l, 1);
        check(first && first->state == interact::QuestState::Open && !entry(l, 9), "nur die erste Quest, offen");
    }
    // Nach dem Gespräch mit der Novizin: "Elesium" erledigt, "River Pirates" läuft.
    const Loaded l = load(vfs, game_dir, "GAME00-quest.PAK");
    if (!l) return;
    const interact::QuestRecord* first = entry(l, 1);
    const interact::QuestRecord* pirates = entry(l, 9);
    check(first && pirates && l.in->journal().accepted().size() == 2, "zwei Einträge");
    if (!first || !pirates) return;
    check(first->state == interact::QuestState::Finished && pirates->state == interact::QuestState::Open, "Zustände");
    check(l.in->text(first->title_key) == "Elesium" && l.in->text(pirates->title_key) == "River Pirates",
          "Titel: " + l.in->text(first->title_key) + " / " + l.in->text(pirates->title_key));
    check(!first->line_keys.empty() && !l.in->text(first->line_keys[0]).empty(), "Zeilen mit Text");
    double x = 0, y = 0;
    check(l.in->compass_target(x, y) && game::unit_to_cell(x) == 3201 && game::unit_to_cell(y) == 2473,
          "Kompass auf den Anführer der Räuber");
    const game::Creature* nun = nullptr;
    for (const game::Creature& c : l.s->population().creatures())
        if (c.dialog_name == "auftrag09") nun = &c;
    check(nun && l.in->talk_icon(*nun) == -1, "die Novizin führt den Folgedialog ohne Zeichen");
    size_t old = 0;
    for (const game::Creature& c : l.s->population().creatures()) old += c.dialog_name == "auftrag10";
    check(old == 0, "ihren ersten Auftrag gibt es nicht noch einmal");
}

SACRED_TEST_DATA(original_world_creatures) {
    Vfs vfs(game_dir, "");
    size_t start_before = 0, outlaws_before = 0;
    {
        const Loaded l = load(vfs, game_dir, "GAME00-quest.PAK");
        if (!l) return;
        start_before = count_creatures(*l.s, game::Origin::Start);
        outlaws_before = count_creatures(*l.s, game::Origin::Start, 313);
        check(start_before == l.s->start_creatures(), "vor dem Kampf fehlt keine Kreatur des Startskripts");
        // Der Räuber östlich der Kapelle steht, wo er im Stand steht (Objekt 705 bei 3265, 2515).
        check(creature_near(*l.s, 313, 3265, 2515) != nullptr, "Räuber an seiner Stelle");
        check(l.save.world.creatures.size() > 600 && !l.save.world.init_sectors.empty() &&
                  l.save.world.active_sectors.size() == 9,
              "Kreaturen und Sektoren gelesen");
    }
    // Danach ist genau dieser Räuber getötet.
    const Loaded l = load(vfs, game_dir, "GAME00-kampf.PAK");
    if (!l) return;
    check(count_creatures(*l.s, game::Origin::Start) + 1 == start_before &&
              count_creatures(*l.s, game::Origin::Start, 313) + 1 == outlaws_before,
          "ein Räuber weniger");
    check(creature_near(*l.s, 313, 3265, 2515, 2) == nullptr, "nicht mehr an seiner Stelle");
    check(creature_near(*l.s, 313, 3247, 2493) != nullptr, "der nächste lebt (Objekt 703)");
    // Die Funktionen je Kreatur stehen im Stand (Liste zu 68 Byte): die des Toten ist fort.
    size_t listed = 0;
    for (const OriginalQuestState::Function& f : l.save.quests.functions) listed += f.name == "tot1";
    check(l.save.quests.functions_valid && listed == 5, "Liste gelesen, fünf Räuber tragen noch tot1");
    size_t tot1 = 0, mage = 0;
    for (const game::Creature& c : l.s->population().creatures()) {
        tot1 += !c.gone && c.death_function == "tot1";
        mage += !c.gone && c.death_function == "tot1_1" && c.sight_function == "onseeall_1";
    }
    check(tot1 == 5 && mage == 1, "in der Sitzung fünfmal tot1 und die Magierin mit beiden Funktionen");
    // Um den Helden steht, was der Stand dort hat.
    size_t saved_near = 0, here = 0;
    const game::Hero& h = l.s->game().hero();
    const int sx = h.cell_x() >> 6, sy = h.cell_y() >> 6;
    for (const OriginalCreature& c : l.save.world.creatures)
        saved_near += c.health > 0 && std::abs((game::unit_to_cell(c.object.x) >> 6) - sx) <= 1 &&
                      std::abs((game::unit_to_cell(c.object.y) >> 6) - sy) <= 1;
    for (const game::Creature& c : l.s->population().creatures())
        here += !c.gone && std::abs(c.sector_x() - sx) <= 1 && std::abs(c.sector_y() - sy) <= 1;
    std::printf("     um den Helden: %zu im Stand, %zu in der Sitzung\n", saved_near, here);
    check(here == saved_near, "so viele Kreaturen wie im Stand");
    size_t elsewhere = 0;
    for (const OriginalCreature& c : l.save.world.creatures)
        if (c.health > 0 && std::abs((game::unit_to_cell(c.object.x) >> 6) - sx) <= 1 &&
            std::abs((game::unit_to_cell(c.object.y) >> 6) - sy) <= 1)
            elsewhere += !creature_near(*l.s, int32_t(c.object.type), game::unit_to_cell(c.object.x),
                                        game::unit_to_cell(c.object.y), 0);
    check(elsewhere == 0, "und jede an ihrer Zelle: " + std::to_string(elsewhere) + " nicht");
}

SACRED_TEST_DATA(original_world_containers) {
    Vfs vfs(game_dir, "");
    {
        // Spielbeginn: nichts geleert.
        const Loaded l = load(vfs, game_dir, "GAME01.PAK");
        if (l) {
            const game::WorldObject* chest = object_at(*l.s, 5201, 3232, 2512);
            check(chest && !l.in->container_emptied(*chest) && l.in->usable_object(*chest), "Truhe am Start voll");
        }
    }
    // Truhe der Kapelle und das Fass im Hof geöffnet.
    const Loaded l = load(vfs, game_dir, "GAME00-gold.PAK");
    if (!l) return;
    const game::WorldObject* chest = object_at(*l.s, 5201, 3232, 2512);
    const game::WorldObject* barrel = object_at(*l.s, 5207, 3225, 2522);
    const game::WorldObject* other = object_at(*l.s, 5209, 3225, 2528);
    check(chest && barrel && other, "Behälter stehen");
    if (!chest || !barrel || !other) return;
    check(l.in->container_emptied(*chest) && l.in->container_emptied(*barrel), "Truhe und Fass sind geleert");
    check(!l.in->container_emptied(*other), "das ungeöffnete Fass nicht");
    check(chest->pose == 170 && barrel->pose == 170, "sie stehen offen");
    check(!l.in->usable_object(*chest), "die leere Truhe ist nicht anklickbar");
    const size_t before = l.in->ground_items().size();
    check(!l.in->use_now(chest->id) && !l.in->use_now(barrel->id), "keine Beute ein zweites Mal");
    check(l.in->ground_items().size() == before, "nichts Neues am Boden");
}

// Karte 3687: was ein Skript gelegt hat und der Stand nicht mehr hat, ist aufgehoben und liegt nicht wieder da
// (außer mit Funktion 41).
SACRED_TEST_DATA(original_take_restored) {
    const script::ScriptTree t = script::ScriptTree::load_dir(path_join(game_dir, "bin/TYPE_NPC_SERAPHIM"));
    check(t.vectoren().find_function("TeleporterRune43") > 0 && interact::take_restored(t, "TeleporterRune43"),
          "Teleporterrune: nur Flächen, die der Stand führt");
    check(!interact::take_restored(t, "SwitchPump65"), "schaltet Auslöser: bleibt liegen");
    check(!interact::take_restored(t, "ot_Brief_10254"), "erschafft eine Kreatur: bleibt liegen");
}

// Die Rune, die erst droprune21 fallen lässt (res:17570, Typ 6023): aus dem Stand mit ihrer Funktion 41.
SACRED_TEST_DATA(original_world_dropped_rune) {
    Vfs vfs(game_dir, "");
    const Loaded l = load(vfs, game_dir, "GAME00-boden.PAK", [](OriginalSave& s) {
        OriginalGroundItem rune = s.world.ground.front();
        rune.object.id = 0x7FFFFFF0u;
        rune.object.type = rune.item.type = 6023;
        rune.object.name_key = 17570;
        s.world.ground.push_back(rune);
    });
    if (!l) return;
    bool taken = false;
    for (const interact::GroundItem& g : l.in->ground_items())
        taken = taken || (g.item.type == 6023 && g.scripted && g.take == "droprune21" && g.name == "res:17570");
    check(taken, "die liegende Rune hat Name und Funktion 41 ihres Datensatzes");
}

SACRED_TEST_DATA(original_world_picked) {
    Vfs vfs(game_dir, "");
    const Loaded full = load(vfs, game_dir, "GAME00-boden.PAK");
    if (!full) return;
    const Loaded empty = load(vfs, game_dir, "GAME00-boden.PAK", [](OriginalSave& s) { s.world.lying.clear(); });
    check(full.save.world.boxes.size() > 500 && full.in->triggers().box_count() == full.save.world.boxes.size(),
          "die Auslöseflächen sind die des Stands");
    size_t before = 0, plain = 0, after = 0;
    for (const interact::GroundItem& g : full.in->ground_items()) {
        before += g.scripted;
        plain += g.scripted && g.take.empty();
    }
    for (const interact::GroundItem& g : empty.in->ground_items()) after += g.scripted;
    std::printf("     Skriptgegenstände: %zu, davon ohne Funktion 41 %zu, ohne Gegenstücke %zu\n", before, plain,
                after);
    check(before > 0 && plain > 0, "die frische Sitzung hat Skriptgegenstände liegen");
    check(after <= before - plain, "ohne Gegenstück im Stand bleiben höchstens die mit Funktion 41");
}

namespace {

// Condition 3A "hero", name.
bool hero_has(interact::Interaction& in, const char* name) {
    script::Operand op;
    op.tag = 0x3A;
    op.s = "HERO";
    op.s2 = name;
    return in.hook_condition(op, script::CallContext()) == 1;
}

bool noted(const Loaded& l, const std::string& words) {
    for (const std::string& n : l.notes)
        if (n.find(words) != std::string::npos) return true;
    return false;
}

}  // namespace

// Items a script gave directly (take402, takeit601) stand only in the list of the save.
SACRED_TEST_DATA(original_world_quest_items) {
    const Vfs vfs(game_dir, "");
    const char* file = "GAME00-quest.PAK";
    {
        const Loaded l = load(vfs, game_dir, file);
        if (!l) return;
        check(!hero_has(*l.in, "res:6029") && !hero_has(*l.in, "res:6033") && l.in->journal().items().empty(),
              "without the list nothing is held");
    }
    const std::vector<uint8_t> plain = read_file(world_save(game_dir, file));
    const Loaded l = load_data(vfs, file, with_quest_items(plain, {{6029, 6029}, {6033, 6033}}), nullptr);
    check(hero_has(*l.in, "res:6029") && hero_has(*l.in, "RES:6033"), "condition 3A knows both");
    check(!hero_has(*l.in, "res:17562"), "and no other");
    check(l.in->journal().accepted().size() == 2, "the rest of the save is read as before");
    const std::vector<interact::QuestItem>& book = l.in->journal().items();
    check(book.size() == 2 && book[0].type == 6029 && book[1].type == 6033 && !l.in->text(book[0].key).empty(),
          "the quest book lists them by name");
    check(!noted(l, "lost"), "nothing is reported as lost");
    const std::vector<uint8_t> own = interact::save_game(*l.s, *l.in);
    std::string error;
    check(interact::load_game(*l.s, *l.in, ByteView(own.data(), own.size()), &error), "own save: " + error);
    check(hero_has(*l.in, "res:6029") && l.in->journal().items().size() == 2, "and our own save keeps them");
}

// An entry without a name key makes the original refuse all later ones (0x5D8402): what a
// function gave that has written its line in the quest book is lost, if the list lacks it.
SACRED_TEST_DATA(original_world_lost_quest_items) {
    const Vfs vfs(game_dir, "");
    const char* file = "GAME00-quest.PAK";
    if (!load(vfs, game_dir, file)) return;
    const std::vector<uint8_t> plain = read_file(world_save(game_dir, file));
    const auto took = [](OriginalSave& s) {
        if (s.quests.book.empty()) return;
        // take402 gives type 6029 and writes this line
        s.quests.book.front().lines.push_back(sacred_hash("R04NQ02_Log_Qziel"));
    };
    const Loaded blocked = load_data(vfs, file, with_quest_items(plain, {{4609, 0}}), took);
    check(noted(blocked, "lost") && noted(blocked, "res:6029"), "the item of take402 is named");
    const Loaded open = load_data(vfs, file, with_quest_items(plain, {{6033, 6033}}), took);
    check(!noted(open, "lost"), "without the nameless entry nothing is");
}
