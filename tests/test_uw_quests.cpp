// Underworld quests that guides call unfinishable or fragile (docs/abweichungen.md, "Underworld-Quests gegen das
// Skript"): Never Trust a Demon (7605 to 7608), Remembrance (7622), Pirate Treasure (9513), the Large Gate (52).
// What the scripts allow must work here too.
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "game/combat.h"
#include "game/session.h"
#include "interact/interaction.h"
#include "script/assembler.h"
#include "script/interpreter.h"

using namespace sacred;
using sacred::test::check;

namespace {

constexpr uint32_t kGladiator = 2, kDaemon = 9;
constexpr const char* kLords[] = {"res:19533", "res:19534", "res:19535"};  // Lord Wayne, Sine Corde, Sir Teppic

struct Underworld {
    Vfs vfs;
    std::unique_ptr<game::GameSession> s;
    std::unique_ptr<interact::Interaction> in;
    Underworld(const std::string& dir, uint32_t hero_class) : vfs(dir, "") {
        game::SessionConfig cfg;
        cfg.hero.hero_class = hero_class;
        cfg.hero.underworld = true;
        cfg.hero.name = "Test";
        cfg.seed = 3868;
        s = std::make_unique<game::GameSession>(vfs, cfg);
        in = std::make_unique<interact::Interaction>(*s);
        while (!s->load_step()) {
        }
    }
    void call(const char* function) const { check(s->interpreter().run_function(function), std::string(function)); }
    void record(const std::string& line) const {
        std::vector<uint8_t> code;
        std::string error;
        check(script::assemble_record(line, code, &error), line + " " + error);
        s->interpreter().run_stream({code.data(), code.size()}, {});
    }
    void wait(double seconds) const {
        for (int i = 0; i < int(seconds * 60); ++i) s->update(1.0 / 60.0);
    }
    bool has(int quest, uint32_t flag) const { return (s->interpreter().quest_flags(quest) & flag) != 0; }
    game::Creature& creature(const std::string& name) const {
        game::Creature* c = s->population().find_creature(name);
        check(c != nullptr, "creature exists: " + name);
        if (!c) throw std::runtime_error("missing creature " + name);
        return *c;
    }
    std::string cell(const std::string& name) const {
        const game::Creature& c = creature(name);
        return std::to_string(c.cell_x()) + "," + std::to_string(c.cell_y());
    }
    // The death a hero's strike would bring: health 0 through the fight, so the death function runs.
    void slay(const std::string& name) const {
        s->combat().script_health(creature(name).id, 0);
        for (int i = 0; i < 10; ++i) {
            s->update(1.0 / 60.0);
            in->update(1.0 / 60.0);
        }
    }
};

}  // namespace

// Attack with 67 ECS_TELEPORT and a negative cell: (cell + 0.5) * 53.6656 without its sign, so -1556 is cell 1555.
SACRED_TEST_DATA(uw_quest_demon_lords) {
    const Underworld w(game_dir, kDaemon);
    check(w.has(7605, script::kQuestSetUp), "the Daemon gets quest 7605 at the start");
    check(w.cell(kLords[0]) == "1769,1580", "Lord Wayne waits at his first place: " + w.cell(kLords[0]));

    w.call("SelfTriggerQuest7605");
    w.slay("res:336");
    w.call("btn_ok_lord_wayne_7605_c");
    check(w.has(7605, script::kQuestFinished) && w.has(7606, script::kQuestSetUp), "7605 ends and sets up 7606");
    check(w.creature(kLords[0]).dialog_name.empty() && !w.creature(kLords[0]).dialog,
          "QIS_OnExit7605 (0A:0) takes Lord Wayne's dialogue");
    check(w.cell(kLords[0]) == "1555,911" && w.cell(kLords[1]) == "1552,911" && w.cell(kLords[2]) == "1558,914",
          "the lords teleport to 7606: " + w.cell(kLords[0]) + " " + w.cell(kLords[1]) + " " + w.cell(kLords[2]));
    check(w.creature(kLords[2]).dialog_name == "dlg_sir_teppic_7606_a", "Sir Teppic offers 7606");

    w.call("SelfTriggerQuest7606");
    w.slay("res:247");
    w.call("btn_ok_sir_teppic_7606_c");
    check(w.has(7607, script::kQuestSetUp), "7606 ends and sets up 7607");
    check(w.cell(kLords[0]) == "1163,851" && w.cell(kLords[1]) == "1163,858" && w.cell(kLords[2]) == "1155,853",
          "the lords teleport to 7607: " + w.cell(kLords[0]) + " " + w.cell(kLords[1]) + " " + w.cell(kLords[2]));

    w.call("SelfTriggerQuest7607");
    w.slay("res:354");
    w.call("btn_ok_lord_herzlos_7607_c");
    w.call("btn_ok_lord_herzlos_7608");
    check(w.has(7608, script::kQuestEntered), "7608 is entered");
    for (const char* lord : kLords) check(w.creature(lord).hostile, std::string("hostile in 7608: ") + lord);
    w.slay(kLords[0]);
    w.slay(kLords[1]);
    check(!w.has(7608, script::kQuestFinished), "two dead lords do not end 7608");
    w.slay(kLords[2]);
    check(w.has(7608, script::kQuestFinished), "7608 ends with the third lord");
}

// 0A of SetNPCState and SetGroupState: takes the dialogue, the last of 09 and 0A counts, and a body that only its
// dialogue held goes. SetGroupState without either takes the dialogue too (0x49F5B9).
SACRED_TEST_DATA(uw_state_takes_dialogue) {
    const Underworld w(game_dir, kDaemon);
    game::Creature& wayne = w.creature(kLords[0]);
    const auto talks = [&wayne] { return wayne.dialog && !wayne.dialog_name.empty(); };
    const auto mute = [&wayne] { return !wayne.dialog && wayne.dialog_name.empty(); };
    const std::string npc = "SetNPCState 01:\"res:19533\" ", give = npc + "09:\"dlg_sir_teppic_7606_a\"";
    w.record(give);
    check(talks(), "09 gives the dialogue");
    w.record(npc + "1F:30");
    check(talks(), "SetNPCState without 09 and 0A keeps it");
    w.record(npc + "0A:0");
    check(mute(), "0A:0 takes it");
    w.record(give + " 0A:0");
    check(mute(), "0A after 09 wins");
    w.record(npc + "0A:0 09:\"dlg_sir_teppic_7606_a\"");
    check(talks(), "09 after 0A wins");
    w.record(npc + "0A:7");
    check(mute(), "no entry of the table has the id 7");

    w.record(give + " 11:9999");
    w.record("SetGroupState 11:9999 0A:0");
    check(mute(), "SetGroupState 0A:0 takes it");
    w.record(give);
    w.record("SetGroupState 11:9999 12");
    check(mute(), "SetGroupState without 09 and 0A takes it as well");
    w.record("SetGroupState 11:9999 09:\"dlg_sir_teppic_7606_a\"");
    check(talks(), "SetGroupState 09 gives it");

    wayne.death_function.clear();
    wayne.flags &= ~0x2000u;
    w.slay(kLords[0]);
    w.wait(30);
    check(wayne.dead && !wayne.gone, "the dialogue holds the body");
    w.record(npc + "0A:0");
    w.wait(1);
    check(wayne.gone, "without it the body goes");
}

// SetGroupState 51 destroys the living members and skips the dead (0x49ED3A, 0x49F0BD, 0x49FAF0).
SACRED_TEST_DATA(uw_group_state_removes_group) {
    const Underworld w(game_dir, kDaemon);
    std::string fallen;
    for (const game::Creature& c : w.s->population().creatures())
        if (fallen.empty() && c.hostile && !c.dead && c.name.rfind("res:", 0) == 0) fallen = c.name;
    for (const std::string& name : {std::string(kLords[0]), std::string(kLords[1]), std::string(kLords[2]), fallen})
        w.record("SetNPCState 01:\"" + name + "\" 11:9999");
    w.record("SetNPCState 01:\"" + fallen + "\" 09:\"dlg_sir_teppic_7606_a\"");
    w.slay(fallen);
    check(w.creature(fallen).dead && !w.s->host().group_is_dead(9999), "one of four is dead");

    w.record("SetGroupState 11:9998 51");
    for (const char* lord : kLords) w.creature(lord);
    w.record("SetGroupState 11:9999 51");
    for (const char* lord : kLords)
        check(w.s->population().find_creature(lord) == nullptr, std::string("removed: ") + lord);
    check(w.s->host().group_is_dead(9999), "nobody of the group is left alive");
    check(w.creature(fallen).dialog_name == "dlg_sir_teppic_7606_a", "the body stays and keeps its dialogue");
    w.wait(1);
    w.creature(fallen);
}

SACRED_TEST_DATA(uw_quest_remembrance) {
    const Underworld w(game_dir, kGladiator);
    check(!w.has(7622, script::kQuestSetUp), "7622 is not there at the start");
    w.s->interpreter().set_up_quest(7622);
    w.call("btn_accept_hanniveko_7622_a");
    check(w.has(7622, script::kQuestEntered), "7622 is entered");
    w.slay("res:179");
    check(w.creature("res:19544").dialog_name == "dlg_7622_hanniveko_c", "his death gives Hanniveko the last dialogue");
    w.call("btn_ok_hanniveko_7622_c");
    check(w.has(7622, script::kQuestFinished), "7622 ends");
}

// Who gets what at the start, and the Large Gate that asks for no glyph.
SACRED_TEST_DATA(uw_quest_start_and_gate) {
    const Underworld daemon(game_dir, kDaemon);
    check(daemon.has(9513, script::kQuestSetUp), "only the Daemon gets Pirate Treasure (9513)");
    const Underworld w(game_dir, kGladiator);
    check(!w.has(9513, script::kQuestSetUp) && !w.has(7605, script::kQuestSetUp), "the Gladiator gets neither chain");

    w.s->interpreter().set_up_quest(52);
    w.s->interpreter().trigger_quest(52);
    for (const char* lock : {"schloss1_oeffnen", "schloss2_oeffnen", "schloss3_oeffnen"}) w.call(lock);
    check(!w.has(52, script::kQuestFinished), "three locks do not end quest 52");
    w.call("schloss4_oeffnen");
    check(w.has(52, script::kQuestFinished) && w.has(53, script::kQuestSetUp),
          "the fourth lock ends quest 52 without any glyph in the bag");
}
