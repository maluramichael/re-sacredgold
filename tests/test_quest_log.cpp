// The quest log's oddities that guides report from the original (docs/abweichungen.md, "Questlog-Eigenheiten"): the
// Demon Horn without an entry, the theft of the Heart logged too early, the goal that stays in Shaddar-Nur. They come
// from the scripts and must be the same here. Also the rules of QuestBook and QuestKompassPos they rest on.
#include <algorithm>
#include <memory>
#include <string>

#include "assets/vfs.h"
#include "check.h"
#include "game/session.h"
#include "interact/interaction.h"
#include "script/interpreter.h"

using namespace sacred;
using sacred::test::check;

namespace {

struct Log {
    Vfs vfs;
    std::unique_ptr<game::GameSession> s;
    std::unique_ptr<interact::Interaction> in;
    explicit Log(const std::string& dir) : vfs(dir, "") {
        game::SessionConfig cfg;
        cfg.hero.hero_class = 1;
        cfg.hero.name = "Test";
        cfg.seed = 3869;
        s = std::make_unique<game::GameSession>(vfs, cfg);
        in = std::make_unique<interact::Interaction>(*s);
        s->load_all();
    }
    void enter(int quest) const {
        s->interpreter().set_up_quest(quest);
        s->interpreter().trigger_quest(quest);
        check(entry(quest).entered(), "quest entered: " + std::to_string(quest));
    }
    void call(const char* function) const { check(s->interpreter().run_function(function), std::string(function)); }
    interact::QuestRecord entry(int quest) const {
        const interact::QuestRecord* q = in->journal().find(quest);
        return q ? *q : interact::QuestRecord{};
    }
    bool has_line(int quest, const std::string& key) const {
        const interact::QuestRecord q = entry(quest);
        return std::count(q.line_keys.begin(), q.line_keys.end(), key) > 0;
    }
    std::string goal(int quest) const {
        const interact::QuestGoal g = entry(quest).goal;
        return g.cell ? std::to_string(g.x) + "," + std::to_string(g.y) : g.object;
    }
};

}  // namespace

SACRED_TEST(quest_log_entry_rules) {
    interact::QuestJournal j;
    j.log(7, 0, "early");
    j.compass_cell(7, 1, 2, 0);
    check(!j.find(7), "a quest that is not entered takes no line and no goal");
    j.event(7, script::QuestEvent::Entered);
    j.log(7, 0, "title");
    for (int i = 0; i < 12; ++i) j.log(7, 1, "line" + std::to_string(i));
    const interact::QuestRecord* q = j.find(7);
    check(q && q->title_key == "title" && q->line_keys.size() == 10 && q->line_keys.back() == "line9",
          "an entry holds the first ten lines");
}

SACRED_TEST_DATA(quest_log_demon_horn) {
    const Log l(game_dir);
    l.enter(55);
    const size_t before = l.in->journal().accepted().size();
    l.call("NimmtDaemonenhorn");
    check(l.entry(55).state == interact::QuestState::Finished, "the horn ends quest 55");
    check(l.in->journal().accepted().size() == before + 1 && l.entry(56).entered(), "only quest 56 is new in the log");
    const std::string title = l.entry(56).title_key;
    check(title == "Res:HQ_5_6_1_Log_Title", "its title is the way to Braverock: " + l.in->display_text(title));
    check(l.has_line(56, "Res:HQ_5_6_1_Log_Qstart") || l.has_line(56, "Res:HQ_5_6_1_Log_Qstart1"),
          "the horn is only told in a line of quest 56");
}

SACRED_TEST_DATA(quest_log_shaddar_nur_goal) {
    const Log l(game_dir);
    script::Interpreter& it = l.s->interpreter();
    l.enter(67);
    check(l.goal(67) == "4322,2405", "named place: the goal is the way to the tower: " + l.goal(67));
    it.set_var("61", 1 << 1);
    l.call("Dialog:DlgOgreGlubba67");
    check(l.goal(67) == "4717,2540", "Glubba sends to the cellar: " + l.goal(67));
    l.call("OMO-1tpreinHQ_Finale_1");
    check(l.goal(67) == "4966,1774", "in the cellar, a passage names the quest by its number: " + l.goal(67));
    l.call("NimmtElementLeere_2");
    l.call("OMO-1tprausHQ_Finale_1");
    check(l.goal(67) == "4609,2876", "back in the tower with the element: " + l.goal(67));
    int32_t bits = 0;
    it.get_var("67", bits);
    it.set_var("67", bits | (1 << 5));
    l.call("Dialog:DlgOgreGlubba67");
    check(l.has_line(67, "Res:HQ_6_7_1_Log_Qoffen"), "book and element are there, the log sends to Shareefa");
    check(l.goal(67) == "4609,2876", "but the goal stays in Shaddar-Nur: " + l.goal(67));
    l.call("OMO-1tprausHQ_6.5c");
    check(l.goal(67) == "2506,2193", "only the way out on foot moves it to the capital: " + l.goal(67));
}

SACRED_TEST_DATA(quest_log_heart_theft) {
    const Log l(game_dir);
    const std::string theft = "res:HQ_7_4_1_Log_Qziel";
    l.enter(74);
    l.call("DaemonStirbt74");
    check(!l.has_line(74, theft), "the dead demon alone logs nothing");
    l.call("TakeHeart74");
    check(l.has_line(74, theft), "taking the Heart logs the theft");
    check(l.entry(74).state == interact::QuestState::Open && !l.s->population().find_creature("res:17548"),
          "although Shaddar has not appeared yet");
}
