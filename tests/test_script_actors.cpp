// Skriptbefehle der Szene (engine/game/script_ops_actors.cpp, docs/module-script.md "Verhalten, Animation, Ton und
// Szene"): Anim-Modus und Warteschlangen, Morph, SetFocus, Kino, AutoSave, ActObj und die Tonnamen von PlaySound.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "game/forge.h"
#include "game/save_io.h"
#include "game/savegame.h"
#include "game/session.h"
#include "gamedata/music_table.h"
#include "gamedata/sound_names.h"
#include "gamedata/sound_pak.h"
#include "interact/interaction.h"
#include "re/inflate.h"
#include "script/netscript.h"
#include "script/script_tree.h"

using namespace sacred;
using sacred::test::check;

namespace {

script::Operand text(uint8_t tag, const std::string& s) {
    script::Operand o;
    o.tag = tag;
    o.s = s;
    return o;
}

script::Operand number(uint8_t tag, int32_t v) {
    script::Operand o;
    o.tag = tag;
    o.count = 1;
    o.v[0] = v;
    return o;
}

void run(game::GameSession& s, uint16_t op, std::initializer_list<script::Operand> operands = {}) {
    script::Record r;
    r.op = op;
    r.operands.assign(operands);
    s.host().world_record(r, script::CallContext());
}

void advance(game::GameSession& s, double seconds) {
    for (int i = 0; i < int(std::lround(seconds / 0.05)); ++i) s.update(0.05);
}

script::ScriptPosition cell(int x, int y, int layer) {
    script::ScriptPosition p;
    p.valid = true;
    p.x = x;
    p.y = y;
    p.layer = layer;
    return p;
}

}  // namespace

SACRED_TEST_DATA(script_actors_sounds) {
    check(script_sound_id("SOUND_FX_THUNDER01") != 0 &&
              script_sound_id("thunder01") == script_sound_id("SOUND_FX_THUNDER01"),
          "Tonname mit und ohne SOUND_FX_, Groß und klein egal");
    check(script_sound_id("SFX_Loc1_SH") == 0 && script_sound_id("") == 0, "unbekannte Namen bleiben stumm");

    // Jeder Name der Skripte, den die Tabelle kennt, liegt in sound.pak.
    SoundPak pak(path_join(game_dir, "PAK/sound.pak"));
    std::set<std::string> known, unknown;
    size_t empty = 0;
    for (const std::string& rel : script::script_directories()) {
        std::string d = rel;
        std::replace(d.begin(), d.end(), '/', '\\');
        for (const char* file : {"FunkCode.bin", "StartCode.bin", "QuestCode.bin"}) {
            const std::vector<uint8_t> data = read_file(path_join(path_join(game_dir, d), file));
            script::for_each_record({data.data(), data.size()}, [&](const script::Record& r) {
                const script::Operand* n = r.op == 104 ? r.find(0x01) : nullptr;
                if (!n) return;
                const uint32_t id = script_sound_id(n->s);
                (id ? known : unknown).insert(n->s);
                if (id && pak.kind(id) == SoundKind::Empty && !music_name(id)) ++empty;
            });
        }
    }
    std::printf("     PlaySound: %zu Namen mit Ton, %zu ohne, Tabelle %zu\n", known.size(), unknown.size(),
                script_sound_count());
    check(known.size() == 843 && unknown.size() == 216 && script_sound_count() == 837 + 66,
          "843 von 1.059 Namen mit Ton");
    // Einzige Ausnahme: SOUND_FX_JINGLE_WATER (6528) ist eine Musikdatei.
    check(empty == 0, "jede Kennung ist in sound.pak belegt oder eine Musik");
}

SACRED_TEST_DATA(script_actors_scene) {
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.sync_sectors = true;
    game::GameSession s(vfs, cfg);
    interact::Interaction in(s);
    s.load_all();
    game::GameScriptHost& host = s.host();
    const game::CellPos st = s.start_cell();

    int32_t type = 0;
    for (const game::Creature& c : s.population().creatures())
        if (!c.name.empty()) type = c.type;
    script::NpcSpawn spawn;
    spawn.name = "res:actor_test";
    spawn.creature_type = type;
    spawn.position = cell(st.x + 2, st.y, st.floor);
    host.create_npc(spawn, script::CallContext());
    const auto npc = [&]() -> game::Creature& { return *s.population().find_creature("res:actor_test"); };
    const auto name = text(0x01, "res:actor_test");

    // Außerhalb des Modus: Wait tut nichts, PlayAnim nur bei Shaddar.
    run(s, 90, {name, number(0x5F, 5)});
    run(s, 91, {name, number(0x0B, 144)});
    check(host.scene().queues.empty() && !npc().scripted_clip, "Wait und PlayAnim ohne Anim-Modus ohne Wirkung");

    // Anim-Modus: erst 2 s warten, dann Teleport, Clip und Morph, in dieser Reihenfolge.
    const double x0 = npc().x;
    run(s, 88);
    run(s, 90, {name, number(0x5F, 2)});
    host.teleport("res:actor_test", cell(st.x + 4, st.y, st.floor), script::CallContext());
    run(s, 91, {name, number(0x0B, 144)});
    run(s, 79, {name, number(0x02, type + 1)});
    run(s, 89);
    check(!host.scene().anim && host.scene().queues.size() == 1 && npc().x == x0 && npc().type == type,
          "alles wartet in der Schlange, der Modus ist wieder aus");

    // Die Schlange steht im Spielstand.
    const std::vector<uint8_t> buf = game::save_session(s);
    game::GameSession t(vfs, cfg);
    t.load_all();
    std::string err;
    check(game::load_session_state(t, ByteView(buf.data(), buf.size()), &err), "Spielstand laden: " + err);
    check(t.host().scene().queues.size() == 1 && t.host().scene().queues.begin()->second.size() == 4 &&
              t.population().find_creature("res:actor_test")->queued,
          "vier Schritte nach dem Laden");

    advance(s, 1.0);
    check(npc().x == x0 && npc().queued, "vor Ablauf der Wartezeit steht sie noch");
    advance(s, 1.5);
    check(npc().x != x0 && npc().type == type + 1 && !npc().queued && host.scene().queues.empty(),
          "nach der Wartezeit Teleport und Morph, Schlange leer");

    // Kino, Blickpunkt, AutoSave.
    run(s, 134);
    run(s, 70, {name});
    check(host.cinema() && host.focus_creature() == &npc(), "Kino an, Kamera bei der Kreatur");
    run(s, 89);
    run(s, 70, {text(0x01, "HERO")});
    check(!host.cinema() && !host.focus_creature(), "Kino aus, Kamera beim Helden");
    run(s, 121, {text(0x1E, "uw_autosave_01")});
    run(s, 121, {number(0x1D, 30000)});
    run(s, 121, {text(0x01, "uw_autosave_13")});
    const std::vector<game::AutoSaveRequest> saves = host.take_autosaves();
    check(saves.size() == 2 && saves[0].key == "uw_autosave_01" && saves[1].number == 30000,
          "AutoSave mit 1E und 1D, nicht mit 01");

    // ActObj öffnet das Objekt.
    script::ObjectSpawn door;
    door.name = "actor_door";
    door.object_type = 5672;
    door.position = cell(st.x + 3, st.y, st.floor);
    host.create_object(door, script::CallContext());
    run(s, 93, {name, text(0x01, "actor_door")});
    check(s.population().find_object("actor_door")->pose == 170, "ActObj öffnet");
}

// Quest 72 at the forge (ScriptAnimShareef): Shareefa lays the five elements one after another (CreateObj naming her,
// queue kind 11); only then AnimEnd72 (CallFunktion naming her, kind 12) runs Init73, which lays the sacred symbol.
SACRED_TEST_DATA(script_actors_forge) {
    const Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.sync_sectors = true;
    game::GameSession s(vfs, cfg);
    const auto in = std::make_unique<interact::Interaction>(s);  // Init73 signals the elements (SetObjState 0x3C)
    s.load_all();
    script::NpcSpawn spawn;
    spawn.name = "res:18237";
    spawn.creature_type = 697;  // Shareefa (Help7)
    spawn.position = cell(6256, 3868, 0);
    s.host().create_npc(spawn, script::CallContext());
    s.interpreter().set_var("72", 6);  // taken (bit 1), at the forge (bit 2, OMO72AhnenSchmiede72)
    s.interpreter().run_function("ScriptAnimShareef");

    const char* const names[] = {"res:18301", "res:18302", "res:18303", "res:18304", "res:18309", "res:18314"};
    const auto there = [&](int i) { return s.population().find_object(names[i]) != nullptr; };
    check(!there(0) && !there(5), "nothing lies before Shareefa's turn");
    int at[6] = {-1, -1, -1, -1, -1, -1};
    for (int tick = 0; tick < 3000 && at[5] < 0; ++tick) {
        advance(s, 0.1);
        for (int i = 0; i < 6; ++i)
            if (at[i] < 0 && there(i)) at[i] = tick;
    }
    bool ordered = at[0] >= 0;
    for (int i = 1; i < 6; ++i) ordered = ordered && at[i] > at[i - 1];
    check(ordered, "five elements one after another, then the symbol");
    for (int i = 0; i < 5; ++i) {
        const game::WorldObject* o = s.population().find_object(names[i]);
        check(o && o->type == 911 + i && o->has_point && o->pose >= game::kForgeSignalled,
              "Init73 signals every element");
    }
}

// Quest 50 (ScriptAni50): SetNPCState 12 on the abbess wakes her so that she fights the ice giants; it must not make
// her the hero's foe (sides decide that, 0x548F60), or the hero's own attacks kill her.
SACRED_TEST_DATA(script_actors_abbess) {
    const Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.sync_sectors = true;
    game::GameSession s(vfs, cfg);
    s.load_all();
    script::NpcSpawn spawn;
    spawn.name = "res:18245";
    spawn.creature_type = 132;  // the abbess: her class is a foe of the heroes, Init59 makes her peaceful (0E)
    spawn.position = cell(1347, 1649, 0);
    script::Record peaceful;
    peaceful.operands.push_back(number(0x0E, 0));
    peaceful.operands.back().kind = script::TagKind::Marker;
    spawn.record = &peaceful;
    s.host().create_npc(spawn, script::CallContext());
    s.interpreter().set_var("50", 0);
    s.interpreter().run_function("ScriptAni50");
    const game::Creature* abbess = s.population().find_creature("res:18245");
    check(abbess && (abbess->flags & 1u) != 0 && !abbess->hostile,
          "tag 12 wakes her, she stays a friend of the heroes");
    check(abbess && !s.combat().attackable(abbess->id), "the hero cannot attack her");
}

// Who is the hero's foe: the sides (0x548F60, table 0x890A30), not the flags word. A CreateNPC without 08/0E keeps
// its type's class as its side; saves without the SIDE section still read bit 0 as a foe.
SACRED_TEST_DATA(script_actors_sides) {
    for (const uint32_t side : {2u, 5u, 8u, 13u, 15u}) check(game::side_hostile(side), "a side the heroes fight");
    for (const uint32_t side : {0u, 1u, 3u, 4u, 6u, 7u}) check(!game::side_hostile(side), "a friend of the heroes");
    const Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.sync_sectors = true;
    game::GameSession s(vfs, cfg);
    s.load_all();
    const game::CellPos st = s.start_cell();
    script::NpcSpawn spawn;
    spawn.position = cell(st.x + 1, st.y + 1, st.floor);
    spawn.name = "foe";
    spawn.creature_type = 76;  // a goblin warrior
    s.host().create_npc(spawn, script::CallContext());
    spawn.name = "friend";
    spawn.creature_type = 297;  // a guard of the garrison, class 7
    s.host().create_npc(spawn, script::CallContext());
    game::Creature* foe = s.population().find_creature("foe");
    game::Creature* other = s.population().find_creature("friend");
    check(foe && foe->hostile && (foe->flags & 1u) == 0, "a goblin without 08 is a foe by its class, not yet awake");
    check(other && !other->hostile, "a guard is a friend by his class");
    if (!foe || !other) return;

    other->flags |= 1u;
    std::vector<uint8_t> save = game::save_session(s);
    std::string err;
    check(game::load_session_state(s, ByteView(save.data(), save.size()), &err) &&
              !s.population().find_creature("friend")->hostile,
          "a woken friend stays a friend after a load");
    // The same save as an older engine wrote it: no SIDE section (renamed to an unknown one, which is skipped).
    const uint8_t tag[4] = {'S', 'I', 'D', 'E'};
    const auto at = std::search(save.begin(), save.end(), tag, tag + 4);
    check(at != save.end(), "the SIDE section is written");
    if (at == save.end()) return;
    *at = 'X';
    const size_t body = save.size() - 12;  // CRC0: tag, length, checksum
    const uint32_t crc = re::crc32(save.data(), body);
    for (int i = 0; i < 4; ++i) save[body + 8 + i] = uint8_t(crc >> (8 * i));
    check(game::load_session_state(s, ByteView(save.data(), save.size()), &err) &&
              s.population().find_creature("friend")->hostile,
          "an older save keeps the foe of bit 0");
}

// Der Weg der Ersten Novizin aus der Kapelle (QIS_OnEnter9, Hauptquest 9): Weg zur Tür, Teleport hinaus, Weg zur
// Treppe, alles in einem Anim-Modus. Sie muss draußen auf dem Boden ankommen (0x59A840; im Original 3237,2524).
SACRED_TEST_DATA(script_actors_novice) {
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.sync_sectors = true;
    game::GameSession s(vfs, cfg);
    interact::Interaction in(s);
    s.load_all();
    s.host().begin(game::Origin::Script);
    // Nach dem Laden steht sie noch draußen; für die Szene steht sie in der Kapelle neben dem Helden.
    const game::CellPos st = s.start_cell();
    s.host().teleport("res:17095", cell(st.x + 1, st.y + 2, st.floor), script::CallContext());
    const int f = s.tree().vectoren().find_function("QIS_OnEnter9");
    check(f > 0, "QIS_OnEnter9 gefunden");
    s.interpreter().run_function(f);
    const game::Creature* c = s.population().find_creature("res:17095");
    check(c && c->queued, "die Novizin hat eine Warteschlange");
    if (!c) return;
    const auto where = [&] {
        c = s.population().find_creature("res:17095");
        std::printf("     Novizin: Zelle %d,%d Ebene %d\n", c->cell_x(), c->cell_y(), c->floor);
    };
    where();
    advance(s, 15.0);
    where();
    check(s.host().scene().queues.empty() && c->floor == 0 && std::abs(c->cell_x() - 3237) <= 1 &&
              std::abs(c->cell_y() - 2524) <= 1,
          "sie steht draußen an der Treppe, die Schlange ist leer");
}
