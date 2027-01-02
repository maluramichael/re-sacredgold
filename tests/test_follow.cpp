// Gefolge des Helden (Karte 3605, docs/module-game.md "Gefolge") an Wilbur aus Quest 43 der Seraphim: Exit43 wirbt
// ihn an (SetNPCState 37), er geht mit, kommt nach einem Sprung nach, bleibt es durch Speichern und Laden, und vor
// Prinz Valor öffnet die Bedingung 40 den Weg.
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "flow/autopilot_sight.h"
#include "game/combat.h"
#include "game/hero_character.h"
#include "game/savegame.h"
#include "game/session.h"
#include "interact/interaction.h"
#include "script/interpreter.h"

using namespace sacred;
using sacred::test::check;

namespace {

constexpr double kDt = 1.0 / 60.0;

struct Camp {
    Vfs vfs;
    std::unique_ptr<game::GameSession> s;
    std::unique_ptr<interact::Interaction> in;
    explicit Camp(const std::string& dir) : vfs(dir, "") {
        game::SessionConfig cfg;
        cfg.hero.hero_class = 1;
        cfg.hero.name = "Testheldin";
        cfg.seed = 3605;
        cfg.sync_sectors = true;
        s = std::make_unique<game::GameSession>(vfs, cfg);
        in = std::make_unique<interact::Interaction>(*s);
        s->load_all();
        s->combat().set_hero_protected(true);
    }
    void run(double seconds) {
        for (long i = 0, n = std::lround(seconds / kDt); i < n; ++i) {
            s->update(kDt);
            in->update(kDt);
        }
    }
    void hero_to(int cx, int cy) {
        s->game().place_hero(game::CellPos{cx, cy, 0});
        run(0.5);
    }
    game::Creature& creature(const char* name) {
        game::Creature* c = s->population().find_creature(name);
        check(c != nullptr, std::string("Kreatur fehlt: ") + name);
        return *c;
    }
    double away(const char* name) {
        const game::Creature& c = creature(name);
        const game::Hero& h = s->game().hero();
        return std::hypot(c.x - h.x, c.y - h.y);
    }
    // A companion waits while a foe is near the hero (CreatureBrain::follow), and where the foes of a sector stand is
    // luck: the cases about his way send them off first.
    void send_foes_off() const {
        for (game::Creature& c : s->population().creatures())
            if (c.hostile && c.origin != game::Origin::Start) c.gone = true;
    }
    void call(const char* function) { check(s->interpreter().run_function(function), std::string(function)); }
};

const char* const kWilbur = "res:18103";
const char* const kValor = "res:18104";

std::string where(Camp& c) {
    const game::Creature& w = c.creature(kWilbur);
    const game::Hero& h = c.s->game().hero();
    return "Wilbur " + std::to_string(w.cell_x()) + "," + std::to_string(w.cell_y()) + " Ebene " +
           std::to_string(w.floor) + ", Heldin " + std::to_string(h.cell_x()) + "," + std::to_string(h.cell_y()) +
           ", Abstand " + std::to_string(int(c.away(kWilbur))) + ", Flags " + std::to_string(w.flags) + ", Gang " +
           std::to_string(int(w.stride)) + ", Tempo " + std::to_string(int(c.s->types().run_speed(w.type)));
}

}  // namespace

SACRED_TEST_DATA(follow_wilbur) {
    Camp c(game_dir);
    c.hero_to(2840, 3198);
    c.call("OrkChampionTot43");  // öffnet die Tür der Hütte
    check(!c.creature(kWilbur).follows(), "vor Exit43 kein Gefolge");
    c.call("OMO42BewegeSoldat42");
    check(c.creature(kValor).dialog_name != "DlgPrinzValor44", "Bedingung 40 ohne Gefolge falsch");

    c.call("Exit43");
    check((c.creature(kWilbur).flags & game::kFollowMask) == game::kFollowCompanion, "Wilbur ist Begleiter");
    check(!c.creature(kWilbur).hostile, "und friedlich");

    // Die Heldin läuft los, Wilbur geht mit und bleibt in ihrer Nähe.
    c.send_foes_off();
    check(c.s->game().walk_to_cell(game::CellPos{2814, 3197, 0}), "Weg nach Westen");
    c.run(15.0);
    check(c.away(kWilbur) <= 260 && c.away(kWilbur) >= 100, "er steht bei ihr: " + where(c));
    check(c.creature(kWilbur).cell_x() < 2830, "aus der Hütte heraus: " + where(c));

    // Nach einem Sprung der Heldin wird er in ihre Nähe geholt.
    c.hero_to(2910, 3390);
    c.run(10.0);
    check(c.away(kWilbur) <= 300, "nach dem Sprung: " + where(c));

    // Der Zustand steht im Spielstand.
    const std::vector<uint8_t> data = game::save_session(*c.s);
    Camp loaded(game_dir);
    std::string error;
    check(game::load_session_state(*loaded.s, ByteView(data.data(), data.size()), &error), error);
    check((loaded.creature(kWilbur).flags & game::kFollowMask) == game::kFollowCompanion, "nach dem Laden im Gefolge");
    loaded.send_foes_off();
    check(loaded.s->game().walk_to_cell(game::CellPos{2907, 3360, 0}), "Weg zum Lager");
    loaded.run(12.0);
    check(loaded.away(kWilbur) <= 300, "folgt nach dem Laden: " + where(loaded));

    // Vor Prinz Valor: die Auslösefläche öffnet den Weg an der Wache vorbei.
    loaded.hero_to(2913, 3320);
    loaded.run(4.0);
    check(!loaded.s->terrain().walkable(2912, 3310, 0), "die Wache sperrt den Weg");
    loaded.call("OMO42BewegeSoldat42");
    check(loaded.creature(kValor).dialog_name == "DlgPrinzValor44", "Valor hat den nächsten Auftrag");
    check(loaded.s->terrain().walkable(2912, 3310, 0), "der Weg ist offen");

    // Nach Quest 44 kämpft er mit (4B), ein späteres Flagwort ändert das nicht; 39 entlässt ihn.
    loaded.call("Init44");
    check((loaded.creature(kWilbur).flags & game::kFollowMask) == game::kFollowFighter, "Gefolgsmann nach Init44");
    loaded.call("kap44");
    check(!loaded.creature(kWilbur).follows(), "39 entlässt ihn");
}

// SAC-6751: a companion who is walking when the hero goes through a gate comes along too. He used to walk on towards
// the far hero until a wall stopped him, and Shareefa stayed behind in the cellar of the monastery (27_buch).
SACRED_TEST_DATA(follow_walking_through_gate) {
    Camp c(game_dir);
    c.hero_to(2840, 3198);
    c.call("OrkChampionTot43");  // opens the door of the hut
    c.call("Exit43");
    c.send_foes_off();
    check(c.s->game().walk_to_cell(game::CellPos{2814, 3197, 0}), "way to the west");
    for (int i = 0; i < 100 && !c.creature(kWilbur).moving(); ++i) c.run(0.1);
    check(c.creature(kWilbur).moving(), "he walks: " + where(c));
    c.hero_to(2910, 3390);
    check(c.away(kWilbur) <= 1100, "put near her at once: " + where(c));
    c.run(10.0);
    check(c.away(kWilbur) <= 300, "and beside her: " + where(c));
}

// Karte 3612: SetTimer an Quest 45. Das erste Gespräch mit Wilbur stellt nur den Zeitgeber, nach 2 Spielminuten
// (5 s) läuft Cutscene1 mit dem Film des zweiten Akts; der Zeitgeber steht im Spielstand.
SACRED_TEST_DATA(follow_timer_cutscene) {
    Camp c(game_dir);
    c.s->interpreter().trigger_quest(45);
    c.s->interpreter().set_var("Cutscene", 2);
    c.call("Dialog:DlgWillbur45");
    c.s->interpreter().set_var("Cutscene", 2);
    c.call("Dialog:DlgWillbur45");  // gleiche Kennung: ersetzt, nicht verdoppelt
    const std::vector<game::ScriptTimer>& t = c.s->host().timers();
    check(t.size() == 1 && t[0].id == 550 && t[0].minutes == 2 && t[0].function == "Cutscene1", "Zeitgeber 550");

    const std::vector<uint8_t> data = game::save_session(*c.s);
    Camp loaded(game_dir);
    std::string error;
    check(game::load_session_state(*loaded.s, ByteView(data.data(), data.size()), &error), error);
    check(loaded.s->host().timers().size() == 1, "steht im Spielstand");
    loaded.s->host().take_movies();
    loaded.run(4.8);
    check(loaded.s->host().timers().size() == 1, "noch nicht fällig");
    loaded.run(0.4);
    check(loaded.s->host().timers().empty(), "gelaufen und entfernt");
    int32_t bits = 0;
    check(loaded.s->interpreter().get_var("45", bits) && (bits & (1 << 5)), "Cutscene1 setzt Bit 5");
    const std::vector<int> films = loaded.s->host().take_movies();
    // Davor kann der Film des ersten Akts (3) aus der Begrüßung der frischen Sitzung stehen.
    check(!films.empty() && films.back() == 4, "Film des zweiten Akts");

    // AttackHero45 stellt den Zeitgeber 45, Wilburs Tod nimmt ihn weg (DelTimer).
    loaded.call("AttackHero45");
    check(loaded.s->host().timers().size() == 1 && loaded.s->host().timers()[0].id == 45, "Zeitgeber 45");
    loaded.call("WillbursTot45");
    check(loaded.s->host().timers().empty(), "DelTimer");
}

// Karte 3611: Baron DeMordrey entsteht im Startskript auf Stockwerk 0, seine Zelle ist am Boden Mauerwerk seines
// Hauses. Wie beim Gehen gehört er auf Stockwerk 1 (0x5FCCB0), auch aus einem älteren Spielstand.
SACRED_TEST_DATA(follow_demordrey_upstairs) {
    Camp c(game_dir);
    c.hero_to(1673, 2358);
    game::Creature& d = c.creature("res:18106");
    check(d.cell_x() == 1676 && d.cell_y() == 2352, "seine Zelle");
    check(!c.s->terrain().walkable(1676, 2352, 0) && c.s->terrain().walkable(1676, 2352, 1), "Mauerwerk am Boden");
    check(d.floor == 1 && d.home_floor == 1, "Stockwerk 1: " + std::to_string(d.floor));
    d.floor = d.home_floor = 0;  // wie ein Spielstand von vorher
    const std::vector<uint8_t> data = game::save_session(*c.s);
    Camp loaded(game_dir);
    std::string error;
    check(game::load_session_state(*loaded.s, ByteView(data.data(), data.size()), &error), error);
    loaded.run(0.5);
    check(loaded.creature("res:18106").floor == 1, "nach dem Laden auf Stockwerk 1");
}

// Karte 3651: der Verrat in Porto Vallum. AttackHero45 macht die Wachen feindlich (SetGroupState), nimmt Wilbur
// das Leben bis auf 15 % (SetHP) und befiehlt die Kämpfe (Attack). Er fällt, seine Leiche bleibt zum Ansprechen.
SACRED_TEST_DATA(follow_betrayal) {
    Camp c(game_dir);
    // Wie auf dem Weg: die Heldin steht beim Hauptmann, Wilbur bei ihr.
    c.s->game().place_hero(game::CellPos{1318, 2241, 0});
    c.run(0.5);
    c.s->brain().place(c.creature(kWilbur), (1316 + 0.5) * 53.66563, (2242 + 0.5) * 53.66563, 0);
    c.s->interpreter().trigger_quest(45);
    c.call("AttackHero45");

    game::Combat& cb = c.s->combat();
    const uint32_t wilbur = c.creature(kWilbur).id, captain = c.creature("res:18107").id;
    const game::CreatureFight* w = cb.fight(wilbur);
    check(w && w->health == w->block.max_health * 15 / 100, "SetHP: Wilbur auf 15 %");
    for (const char* name : {"res:18108", "res:18109", "res:18110", "res:18111", "res:18112"}) {
        const game::Creature& g = c.creature(name);
        const game::CreatureFight* f = cb.fight(g.id);
        check(g.hostile && g.death_function == "Group45Tot", std::string("SetGroupState: ") + name);
        check(f && f->target == wilbur && f->phase == game::CreatureFight::Phase::Engaged,
              std::string("Attack Gruppe gegen Wilbur: ") + name);
    }
    check(w->target != 0 && w->target != wilbur, "Attack: Wilbur gegen eine Wache");
    const game::CreatureFight* cap = cb.fight(captain);
    check(cap && cap->target == 0 && cap->phase == game::CreatureFight::Phase::Engaged,
          "Attack: Hauptmann gegen die Heldin");

    // The autopilot goes for the guards that strike Wilbur, not for the captain that strikes the heroine.
    const uint32_t foe = flow::friends_foe(*c.s, 16, {});
    check(foe && foe != captain && flow::fights_friend(*c.s, foe) && !flow::fights_friend(*c.s, captain),
          "a guard strikes a friend, the captain does not");
    const uint32_t next = flow::friends_foe(*c.s, 16, {foe});
    check(next && next != foe, "the one he gave up on is left out");

    // Die Gegner stehen im Spielstand.
    const std::vector<uint8_t> data = game::save_session(*c.s);
    Camp loaded(game_dir);
    std::string error;
    check(game::load_session_state(*loaded.s, ByteView(data.data(), data.size()), &error), error);
    const game::CreatureFight* lg = loaded.s->combat().fight(loaded.creature("res:18108").id);
    check(lg && lg->target == loaded.creature(kWilbur).id, "Gegner nach dem Laden");

    // Ohne den Zeitgeber 45 allein durch die Wachen.
    c.s->host().remove_timers(45);
    const uint64_t kills = cb.stats().kills;
    const uint32_t xp = c.s->character().sheet().experience;
    double t = 0;
    while (!c.creature(kWilbur).dead && t < 90) {
        c.run(0.5);
        t += 0.5;
    }
    std::printf("     Wilbur fällt nach %.1f s\n", t);
    check(c.creature(kWilbur).dead, "die Wachen töten Wilbur");
    check(cb.stats().kills == kills && c.s->character().sheet().experience == xp, "nicht der Sieg der Heldin");
    c.run(30);
    const game::Creature& body = c.creature(kWilbur);
    check(!body.gone && body.dead && body.dialog_name == "DlgWillbur45", "die Leiche bleibt mit ihrem Dialog");
    check(c.in->talk_of(body) == "DlgWillbur45", "ansprechbar");
}

// Der andere Weg: nach fünf Spielminuten nimmt der Zeitgeber 45 Wilbur das Leben (SetHP 0), Init51 gibt die Leiche
// frei und legt den sterbenden Soldaten hin (SetHP 0 gleich nach CreateNPC).
SACRED_TEST_DATA(follow_betrayal_timer) {
    Camp c(game_dir);
    c.s->interpreter().trigger_quest(45);
    c.call("AttackHero45");
    c.run(14);
    check(c.s->host().timers().empty(), "Zeitgeber 45 ist gelaufen");
    check(c.creature(kWilbur).dead && c.creature(kWilbur).dialog_name == "DlgWillbur45", "Wilbur liegt");
    c.run(25);
    c.s->interpreter().trigger_quest(51);
    c.call("Init51");
    check(c.creature("res:18203").dead, "SetHP 0: der Soldat stirbt, wie er kommt");
    check(c.creature(kWilbur).dialog_name.empty(), "80 nimmt Wilbur den Dialog");
    c.run(1);
    check(c.s->population().find_creature(kWilbur) == nullptr || c.creature(kWilbur).gone, "die Leiche geht");
    c.run(30);
    check(!c.creature("res:18203").gone, "der Soldat bleibt liegen");
}

// Card 6026: the last function of the game (GAMEEND_WIRKLICH81) plays the end film (GameEnd, MovieCue 2) and asks for
// the way back to the main menu (InfoPlayer 6, 0x4AE350 calls the leave routine 0x756250); the shell leaves once the
// film is over.
SACRED_TEST_DATA(follow_game_end_leaves) {
    Camp c(game_dir);
    c.s->host().take_movies();
    c.s->host().take_leave_game();
    c.call("GAMEEND_WIRKLICH81");
    const std::vector<int> films = c.s->host().take_movies();
    check(!films.empty() && films.back() == 2, "GameEnd: the end film");
    check(c.s->host().take_leave_game(), "InfoPlayer 6 asks to leave the game");
    check(!c.s->host().take_leave_game(), "and only once");
}
