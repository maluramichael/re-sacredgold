// Autopilot (engine/flow/autopilot.h, docs/durchspielen.md): Routen enthalten nur Befehle eines Spielers, Ablauf von
// Ende, Hänger und vermerkter Lücke gegen eine Attrappe, Fensterlage des Schaufensters (unsichtbar) und, mit
// Spieldaten, der ganze Lauf mit sacred.exe neben diesem Testprogramm.
#include "platform/os.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "flow/autopilot.h"
#include "flow/autopilot_gates.h"
#include "flow/showcase.h"
#include "game/game.h"
#include "game/session.h"
#include "interact/interaction.h"
#include "platform/window.h"

using namespace sacred;
using namespace sacred::flow;
using sacred::test::check;

namespace {

std::string route_dir() {
    return std::string(SACRED_SOURCE_DIR) + "/tests/playthrough";
}

bool rejects(const std::string& line) {
    try {
        parse_route("x", line);
        return false;
    } catch (const std::exception&) {
        return true;
    }
}

// Hauptmenü ohne Sitzung: jedes Ziel liegt bei (100, 200).
struct MenuView final : AutopilotView {
    State now = State::Menu;
    game::View view;
    std::vector<scene::ActorHit> none;
    State state() const override { return now; }
    game::GameSession* session() override { return nullptr; }
    const interact::Interaction* interaction() override { return nullptr; }
    const game::View& camera() const override { return view; }
    int width() const override { return 1024; }
    int height() const override { return 768; }
    bool target(const std::string&, float& x, float& y) override {
        x = 100, y = 200;
        return true;
    }
    AutopilotPick pick(float, float) override { return {}; }
    const std::vector<scene::ActorHit>& hits() override { return none; }
    bool item_label(uint32_t, float&, float&) override { return false; }
    bool dialog_point(int, float&, float&) override { return false; }
    bool inventory_open() const override { return false; }
};

struct Run {
    AutopilotResult result = AutopilotResult::Running;
    int presses = 0;
    bool game_commands = false;
};

Run drive(const std::string& route) {
    Autopilot pilot({parse_route("probe", route)}, "", [](const std::string&) {});
    MenuView v;
    Run r;
    bool left = false;
    for (int i = 0; i < 2000 && pilot.result() == AutopilotResult::Running; ++i) {
        const ScriptFrame f = pilot.frame(v);
        if (f.left && !left && f.pointer && f.mouse_x == 100 && f.mouse_y == 200) ++r.presses;
        left = f.left;
        r.game_commands = r.game_commands || !f.game.empty();
    }
    r.result = pilot.result();
    return r;
}

}  // namespace

SACRED_TEST(autopilot_routes_only_player_commands) {
    // Alle Routen des Repos lassen sich lesen: andere Befehle als die eines Spielers kennt der Leser nicht.
    const std::vector<RouteSection> all = load_routes(route_dir());
    size_t steps = 0;
    for (const RouteSection& s : all) steps += s.steps.size();
    check(all.size() >= 7 && steps > 60,
          "Routen: " + std::to_string(all.size()) + " Abschnitte, " + std::to_string(steps) + " Befehle");
    check(all.front().name == "01_start", "der Lauf beginnt beim Programmstart");
    for (const int hero_class : {2, 3, 4, 5, 6, 8, 9}) {
        const std::vector<RouteSection> own = load_routes(route_dir(), hero_class);
        size_t porto = 0;
        while (porto < own.size() && own[porto].name != "09_porto") ++porto;
        check(own.front().name == "01_start" && porto > 1 && porto < own.size() && own.back().name == all.back().name,
              "class " + std::to_string(hero_class) + ": own start, then the common chapters from 09_porto to the end");
    }
    bool refused = true;
    for (const char* cheat : {"tp 1 2", "spawn 76 1 2", "attack", "give 5", "setvar a 1", "load 6", "save 6",
                              "cell 1 2", "cam 1 2", "follow", "zoom 2", "skip", "quit"})
        refused = refused && rejects(cheat);
    check(refused, "Teleport, Spawn, Geschenke, gesetzter Zustand und Laden eines Platzes sind keine Befehle");
    check(rejects("walk 1") && rejects("answer") && !rejects("walk 1 2 # Kommentar"), "Zahl der Werte wird geprüft");
    check(!rejects("wary on") && !rejects("wary 13") && rejects("wary"),
          "marches round the enemies, so many cells away");
    check(!rejects("buy 9 1 2 3 4") && rejects("buy 9 1 2 3 4 5"), "a purchase names up to two merchants");
}

SACRED_TEST(autopilot_ends) {
    const Run done = drive("step S1\nawait menu\nclick campaign\nclick start\n");
    check(done.result == AutopilotResult::Done && done.presses == 2 && !done.game_commands,
          "zwei Klicks auf Ziele, keine Spielbefehle, Ende 0");
    check(drive("limit 2\nawait game\n").result == AutopilotResult::Stuck, "Zeitgrenze: Hänger");
    check(drive("limit 2\ngap bekannt\nawait game\n").result == AutopilotResult::KnownGap, "Hänger nach gap");
    check(drive("gap bekannt\nawait menu\n").result == AutopilotResult::GapClosed, "Lücke geschlossen");
}

// A click on loot under the options button opened the game menu, and "march" waited in it without a word (SAC-5822).
SACRED_TEST(autopilot_leaves_the_game_menu) {
    // Presses of Esc until the run ends or 2000 frames are over; closes: Esc works on the menu.
    const auto drive_menu = [](MenuView& v, const std::string& route, bool closes, AutopilotResult& result) {
        Autopilot pilot({parse_route("probe", route)}, "", [](const std::string&) {});
        int escapes = 0;
        for (int i = 0; i < 2000 && pilot.result() == AutopilotResult::Running; ++i) {
            if (!pilot.frame(v).esc) continue;
            ++escapes;
            if (closes) v.now = State::Playing;
        }
        result = pilot.result();
        return escapes;
    };
    AutopilotResult result = AutopilotResult::Running;
    MenuView v;
    v.now = State::GameMenu;
    constexpr bool kCloses = true;
    check(drive_menu(v, "march 10 10", kCloses, result) == 1 && result == AutopilotResult::Running,
          "Esc once, then the step goes on");
    v.now = State::GameMenu;
    const int tries = drive_menu(v, "march 10 10", !kCloses, result);
    check(tries == 5 && result == AutopilotResult::Stuck,
          "a menu that stays open ends the run, tries: " + std::to_string(tries));
    v.now = State::Menu;
    check(drive_menu(v, "march 10 10", !kCloses, result) == 0 && result == AutopilotResult::Stuck,
          "in the main menu the step fails at once");
    v.now = State::GameMenu;
    check(drive_menu(v, "await gamemenu\nclick menu", !kCloses, result) == 0 && result == AutopilotResult::Done,
          "steps for the menu leave it open");
}

// A film that began and ended within the step before counts for "await movie", an older one does not (SAC-5930).
SACRED_TEST(autopilot_await_movie_counts_the_step_before) {
    // Playing, a film from frame 10 until he skips it, then playing again.
    const auto drive_film = [](const std::string& route) {
        Autopilot pilot({parse_route("probe", route)}, "", [](const std::string&) {});
        MenuView v;
        for (int i = 0; i < 2000 && pilot.result() == AutopilotResult::Running; ++i) {
            if (i < 10) v.now = State::Playing;
            if (i == 10) v.now = State::Movie;
            if (pilot.frame(v).esc) v.now = State::Playing;
        }
        return pilot.result();
    };
    check(drive_film("limit 10\nwait 2\nawait movie\nawait game skip\n") == AutopilotResult::Done,
          "the film ran during the wait before");
    check(drive_film("limit 10\nawait movie\nawait game skip\n") == AutopilotResult::Done, "the film comes later");
    check(drive_film("limit 10\nwait 2\nwait 1\nawait movie\n") == AutopilotResult::Stuck,
          "a film two steps before does not count");
    check(drive_film("limit 10\nawait movie\nawait game skip\nawait movie\n") == AutopilotResult::Stuck,
          "one film counts once");
}

namespace {

// A session without the scripts' figures: a click walks as in the game shell, the camera follows the hero.
struct WalkView : AutopilotView {
    game::GameSession& s;
    game::View view;
    std::vector<scene::ActorHit> none;
    game::CellPos covered;  // something lies on this cell: a click on its tile up to this share of it picks that
    double share = 0;
    explicit WalkView(game::GameSession& session) : s(session) { view.width = 1024, view.height = 768; }
    State state() const override { return State::Playing; }
    game::GameSession* session() override { return &s; }
    const interact::Interaction* interaction() override { return nullptr; }
    const game::View& camera() const override { return view; }
    int width() const override { return view.width; }
    int height() const override { return view.height; }
    bool target(const std::string&, float&, float&) override { return false; }
    AutopilotPick pick(float x, float y) override {
        AutopilotPick k;
        double sx = 0, sy = 0;
        game::cell_to_screen(s.terrain(), view, covered.x, covered.y, covered.floor, sx, sy);
        if (std::abs(x - sx) / 48.0 + std::abs(y - sy) / 24.0 < share) k.object = 1;
        return k;
    }
    const std::vector<scene::ActorHit>& hits() override { return none; }
    bool item_label(uint32_t, float&, float&) override { return false; }
    bool dialog_point(int, float&, float&) override { return false; }
    bool inventory_open() const override { return false; }
};

// Seconds until the hero walks into the cell from the start, -1 when he does not within the limit.
// blocked: so many seconds nothing on its tile can be clicked.
double seconds_onto(WalkView& v, const game::CellPos& start, const game::CellPos& gate, double blocked) {
    game::GameSession& s = v.s;
    constexpr double kStep = 1.0 / 60.0;
    constexpr int kFrames = 30 * 60;
    game::Game& g = s.game();
    g.place_hero(start);
    const std::string route = "limit 60\ngate " + std::to_string(gate.x) + " " + std::to_string(gate.y) + " 0 0\n";
    Autopilot pilot({parse_route("probe", route)}, "", [](const std::string&) {});
    const double share = v.share;
    bool left = false;
    game::CellPos before = g.hero().cell();
    for (int i = 0; i < kFrames; ++i) {
        v.view.center_on_units(g.hero().x, g.hero().y);
        v.share = i * kStep < blocked ? 1.01 : share;
        const ScriptFrame f = pilot.frame(v);
        game::CellPos c;
        if (f.left && !left && game::screen_to_cell(s.terrain(), v.view, f.mouse_x, f.mouse_y, g.hero().floor, c)) {
            double ux = 0, uy = 0;
            game::click_point(v.view, f.mouse_x, f.mouse_y, c, ux, uy);
            g.walk_to(ux, uy, c.floor);
        }
        left = f.left;
        g.update(kStep);
        const game::CellPos now = g.hero().cell();
        const bool entered = now.x == gate.x && now.y == gate.y && (before.x != gate.x || before.y != gate.y);
        if (entered) return i * kStep;
        before = now;
    }
    return -1;
}

}  // namespace

// "gate" onto a trigger area of one cell (the compass at 513,4386 in the canals) from every cell around it, and from
// the cell itself: the area only fires when he walks in (SAC-5930).
SACRED_TEST_DATA(autopilot_gate_reaches_one_cell) {
    const Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.exe_path_search = true;
    cfg.sector_functions = false;
    game::GameSession s(vfs, cfg);
    s.load_all();
    const game::CellPos gate{513, 4386, 0};
    struct Case {
        const char* name;
        double share, blocked;
    };
    // Blocked for a while he gets stuck, and from then on every click went to the cells next to it.
    for (const Case& k :
         {Case{"free cell", 0, 0}, Case{"loot in its middle", 0.4, 0}, Case{"blocked at first", 0, 10}}) {
        WalkView v(s);
        v.covered = gate;
        int starts = 0;
        double longest = 0;
        std::string missed;
        for (int i = 0; i < 49; ++i) {
            const game::CellPos from{gate.x + i % 7 - 3, gate.y + i / 7 - 3, 0};
            if (!s.terrain().walkable(from.x, from.y, 0)) continue;
            ++starts;
            v.share = k.share;
            const double t = seconds_onto(v, from, gate, k.blocked);
            longest = (std::max)(longest, t);
            if (t < 0) missed += " " + std::to_string(from.x) + "," + std::to_string(from.y);
        }
        check(starts > 20 && missed.empty(), std::string(k.name) + ", from " + std::to_string(starts) +
                                                 " cells, longest " + std::to_string(longest) + " s, missed:" + missed);
    }
}

// The portal beside the plinth of 41_herz took him up while he still waited, and the hunt below never ended (SAC-6342).
SACRED_TEST(autopilot_gate_taken_early) {
    const game::CellPos plinth{6051, 2515, 0}, palace{2348, 1943, 0}, elsewhere{2384, 2037, 0};
    const auto lands_on = [](const std::string& route, const game::CellPos& from, const game::CellPos& to) {
        return gate_taken_early(parse_route("probe", route), 0, from, to);
    };
    const std::string gate = "gate 6050 2521 2348 1943\n";
    const std::string route = "wait 10\nhunt 6063 2514 20\nshot a\nmarch 6055 2516 2\narea 6048 2514\n" + gate;
    check(lands_on(route, plinth, palace) == 5, "goes on at the gate");
    check(lands_on(route, plinth, elsewhere) == 0, "another teleport changes nothing");
    check(lands_on(route, {2340, 1943, 0}, palace) == 0, "walking up to the place is no teleport");
    check(lands_on("wait 10\nexpect quest 74 open\n" + gate, plinth, palace) == 0, "a check is never left out");
    check(lands_on("wait 10\ngate 10 10 900 900\n" + gate, plinth, palace) == 0, "only the next gate counts");
    check(lands_on("wait 10\n", plinth, palace) == 0, "no gate left");
}

SACRED_TEST_DATA(autopilot_goes_on_behind_a_gate) {
    const Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.exe_path_search = true;
    cfg.sector_functions = false;
    game::GameSession s(vfs, cfg);
    s.load_all();
    WalkView v(s);
    s.game().place_hero({6051, 2515, 0});
    Autopilot pilot({parse_route("probe", "limit 20\nwait 5\nhunt 6063 2514 20\ngate 6050 2521 2348 1943\n")}, "",
                    [](const std::string&) {});
    for (int i = 0; i < 1500 && pilot.result() == AutopilotResult::Running; ++i) {
        if (i == 60) s.game().place_hero({2348, 1943, 0});
        pilot.frame(v);
    }
    check(pilot.result() == AutopilotResult::Done, "the portal took him during the wait: the hunt is left out");
}

namespace {

// A foe near the hero whose picture takes the clicks and that no blow hurts, as a boss behind a wall does.
struct FoeView final : AutopilotView {
    game::GameSession& s;
    game::View view;
    uint32_t foe = 0;
    std::vector<scene::ActorHit> drawn;
    const interact::Interaction* talks = nullptr;
    std::set<std::pair<int, int>> struck_from;  // cells the hero stood on when he clicked the foe
    explicit FoeView(game::GameSession& session) : s(session) { view.width = 1024, view.height = 768; }
    State state() const override { return State::Playing; }
    game::GameSession* session() override { return &s; }
    const interact::Interaction* interaction() override { return talks; }
    const game::View& camera() const override { return view; }
    int width() const override { return view.width; }
    int height() const override { return view.height; }
    bool target(const std::string&, float&, float&) override { return false; }
    AutopilotPick pick(float x, float y) override {
        AutopilotPick k;
        for (const scene::ActorHit& h : drawn)
            if (x >= h.x0 && x <= h.x1 && y >= h.y0 && y <= h.y1) k.enemy = h.id;
        return k;
    }
    const std::vector<scene::ActorHit>& hits() override { return drawn; }
    bool item_label(uint32_t, float&, float&) override { return false; }
    bool dialog_point(int, float&, float&) override { return false; }
    bool inventory_open() const override { return false; }

    void draw() {
        const game::Hero& h = s.game().hero();
        view.center_on_units(h.x, h.y);
        drawn.clear();
        for (const game::Creature& c : s.population().creatures()) {
            if (c.id != foe) continue;
            scene::ActorHit hit;
            hit.kind = scene::ActorHit::Creature;
            hit.id = foe;
            double x = 0, y = 0;
            game::cell_to_screen(s.terrain(), view, c.cell_x(), c.cell_y(), c.floor, x, y);
            hit.x0 = float(x) - 10, hit.x1 = float(x) + 10, hit.y0 = float(y) - 40, hit.y1 = float(y);
            drawn.push_back(hit);
        }
    }
};

struct HuntResult {
    AutopilotResult result = AutopilotResult::Running;
    std::string report;
    size_t cells = 0;  // from which he struck
    int beside = 0;    // clicks beside the picture, which the game does not take
};

// The hero before the chapel hunts one orc that he cannot hurt, three cells away or on the cell named. For the first
// `turned` seconds the orc is on his side (Conversion).
HuntResult hunt_unhurt(const std::string& game_dir, const std::string& route, game::CellPos at = {3240, 2527, 0},
                       double turned = 0) {
    const Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.exe_path_search = true;
    cfg.sector_functions = false;
    game::GameSession s(vfs, cfg);
    s.load_all();
    for (game::Creature& c : s.population().creatures()) c.gone = true;
    s.population().compact();
    s.game().place_hero({3237, 2527, 0});
    game::Creature orc;
    orc.type = 76;
    orc.name = "TheLeader";
    orc.hostile = true;
    orc.x = orc.home_x = game::cell_center_units(at.x);
    orc.y = orc.home_y = game::cell_center_units(at.y);
    FoeView v(s);
    v.foe = s.population().add_creature(orc).id;
    s.combat().ensure(v.foe)->health = 4418;
    const auto turn_for = [&](double seconds) {
        game::Combat::ArtEffect conversion;
        conversion.kind = game::Combat::ArtEffect::Kind::Convert;
        conversion.amount = seconds;
        s.combat().apply_art_effect(0, v.foe, conversion);
    };
    if (turned > 0) {
        turn_for(turned);
        check(!s.combat().attackable(v.foe), "a turned foe cannot be attacked");
    }
    HuntResult out;
    Autopilot pilot({parse_route("probe", route)}, "", [&](const std::string& line) { out.report += line + "\n"; });
    constexpr double kStep = 1.0 / 60.0;
    constexpr int kFrames = 20 * 60 * 60;
    bool left = false;
    for (int i = 0; i < kFrames && pilot.result() == AutopilotResult::Running; ++i) {
        if (turned > 0 && i == int(turned / kStep)) turn_for(0);  // the clock of the arts stands still here
        v.draw();
        const ScriptFrame f = pilot.frame(v);
        game::Game& g = s.game();
        game::CellPos c;
        if (f.left && !left) {
            if (f.mouse_x < 0 || f.mouse_y < 0 || f.mouse_x >= v.width() || f.mouse_y >= v.height()) {
                ++out.beside;
            } else if (v.pick(f.mouse_x, f.mouse_y).enemy) {
                g.stop();
                v.struck_from.insert({g.hero().cell_x(), g.hero().cell_y()});
            } else if (game::screen_to_cell(s.terrain(), v.view, f.mouse_x, f.mouse_y, 0, c)) {
                double x = 0, y = 0;
                game::click_point(v.view, f.mouse_x, f.mouse_y, c, x, y);
                g.walk_to(x, y, c.floor);
            }
        }
        left = f.left;
        g.update(kStep);
    }
    out.result = pilot.result();
    out.cells = v.struck_from.size();
    return out;
}

}  // namespace

// Shaddar outlived the hunt in 44_vilya, and the run stopped a section later at a film that never came (SAC-7759).
SACRED_TEST_DATA(autopilot_named_hunt_needs_the_kill) {
    const HuntResult r = hunt_unhurt(game_dir, "limit 1200\nhunt 3240 2527 10 TheLeader\n");
    check(r.result == AutopilotResult::Stuck, "he lives: the section is not done");
    const size_t at = r.report.find("TheLeader");
    const std::string line = at == std::string::npos ? "" : r.report.substr(at, r.report.find('\n', at) - at);
    check(line.find("type 76") != std::string::npos && line.find("4418") != std::string::npos,
          "the report names him, his type and his health: " + line);
    check(r.report.find("Zeitgrenze") == std::string::npos, "he ends it himself, before the time limit");
    check(r.cells >= 6, "he tried the cells around him, struck from " + std::to_string(r.cells));
}

// Shaddar stood seven cells from her, 28 pixels left of the picture: 300 clicks went there, she did not take a step,
// and the hunt gave him up unhurt (Vampiress, seed 1 on a99d812, SAC-7759).
SACRED_TEST_DATA(autopilot_hunt_walks_to_a_foe_beside_the_picture) {
    const HuntResult r = hunt_unhurt(game_dir, "limit 1200\nhunt 3230 2531 10\n", {3230, 2531, 0});
    check(r.cells > 0, "he walks up to him and strikes");
    check(r.beside == 0, "no click beside the picture, there were " + std::to_string(r.beside));
}

SACRED_TEST_DATA(autopilot_unnamed_hunt_gives_up) {
    const HuntResult r = hunt_unhurt(game_dir, "limit 1200\nhunt 3240 2527 10\n");
    check(r.result == AutopilotResult::Done, "a foe without a name that he cannot hurt is left behind");
}

// She turned the gate keeper of Khorad-Nur with Conversion. The hunt saw nobody left to attack, his key stayed with him
// and the gate shut (22_khorad_nur, seed 3 on 4ba3a06, SAC-6744).
SACRED_TEST_DATA(autopilot_named_hunt_waits_for_a_turned_foe) {
    constexpr double kTurned = 40;
    const game::CellPos at{3240, 2527, 0};
    const HuntResult unnamed = hunt_unhurt(game_dir, "limit 1200\nhunt 3240 2527 10\n", at, kTurned);
    check(unnamed.result == AutopilotResult::Done && unnamed.cells == 0, "without a name the hunt ends, he lives");
    const HuntResult named = hunt_unhurt(game_dir, "limit 1200\nhunt 3240 2527 10 TheLeader\n", at, kTurned);
    check(named.cells > 0, "by name he waits until the foe is one again and strikes");
}

namespace {

// A switch beside the hero, and before it, when there is one, a sleeping foe whose picture takes every click.
struct SwitchView final : WalkView {
    uint32_t lever = 0, foe = 0;
    const interact::Interaction& in;
    std::vector<scene::ActorHit> drawn;
    SwitchView(game::GameSession& session, const interact::Interaction& i) : WalkView(session), in(i) {}
    const interact::Interaction* interaction() override { return &in; }
    const std::vector<scene::ActorHit>& hits() override { return drawn; }
    AutopilotPick pick(float x, float y) override {
        AutopilotPick k;
        for (const scene::ActorHit& h : drawn)
            if (x >= h.x0 && x <= h.x1 && y >= h.y0 && y <= h.y1) (foe ? k.enemy : k.object) = foe ? foe : lever;
        return k;
    }
    void draw(uint32_t id, scene::ActorHit::Kind kind, const game::CellPos& at) {
        double x = 0, y = 0;
        game::cell_to_screen(s.terrain(), view, at.x, at.y, at.floor, x, y);
        scene::ActorHit hit;
        hit.kind = kind;
        hit.id = id;
        hit.x0 = float(x) - 20, hit.x1 = float(x) + 20, hit.y0 = float(y) - 40, hit.y1 = float(y);
        drawn.push_back(hit);
    }
};

enum class Before { Nothing, Foe };  // what stands before the switch

struct SwitchResult {
    AutopilotResult result = AutopilotResult::Running;
    bool used = false;
    int clicks = 0, strikes = 0;
};

// "touch" at a switch like the one of the dam. The game drops the first `lost` clicks on it, a foe before it falls
// after three strikes.
SwitchResult touch_switch(const std::string& game_dir, int lost, Before before) {
    constexpr int kSwitch = 6093, kStrikes = 3;
    const Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.exe_path_search = true;
    cfg.sector_functions = false;
    game::GameSession s(vfs, cfg);
    interact::Interaction in(s);
    s.load_all();
    for (game::Creature& c : s.population().creatures()) c.gone = true;
    s.population().compact();
    s.game().place_hero({3237, 2527, 0});
    SwitchView v(s, in);
    v.view.center_on_units(s.game().hero().x, s.game().hero().y);
    const game::CellPos at{3238, 2527, 0};
    game::WorldObject lever;
    lever.type = kSwitch;
    lever.name = "TheSwitch";
    lever.cx = at.x, lever.cy = at.y;
    lever.x = game::cell_center_units(at.x), lever.y = game::cell_center_units(at.y);
    v.lever = s.population().add_object(lever).id;
    v.draw(v.lever, scene::ActorHit::Object, at);
    if (before == Before::Foe) {
        game::Creature orc;
        orc.type = 76;
        orc.hostile = true;
        orc.x = orc.home_x = lever.x;
        orc.y = orc.home_y = lever.y;
        v.foe = s.population().add_creature(orc).id;
        s.combat().ensure(v.foe)->health = 1000;
        v.draw(v.foe, scene::ActorHit::Creature, at);
    }

    SwitchResult out;
    Autopilot pilot({parse_route("probe", "limit 120\ntouch TheSwitch\n")}, "", [](const std::string&) {});
    bool left = false;
    for (int i = 0; i < 120 * 60 && pilot.result() == AutopilotResult::Running; ++i) {
        const ScriptFrame f = pilot.frame(v);
        const AutopilotPick k = f.left && !left ? v.pick(f.mouse_x, f.mouse_y) : AutopilotPick();
        if (k.object && ++out.clicks > lost) in.click_object(k.object);
        if (k.enemy && ++out.strikes == kStrikes) {
            for (game::Creature& c : s.population().creatures()) c.gone = true;
            v.foe = 0;
            v.drawn.pop_back();
        }
        left = f.left;
    }
    out.result = pilot.result();
    const game::WorldObject* o = s.population().find_object("TheSwitch");
    out.used = o && in.container_emptied(*o);
    return out;
}

}  // namespace

// The pump switch of the dam stayed unused, but the step "touch" went on because the Battle Mage stood beside it. The
// way out of the mine opens without the switch, and one section later the sunken fortress was shut (seed 1 on a99d812,
// SAC-7760).
SACRED_TEST_DATA(autopilot_touch_needs_the_switch_to_work) {
    const SwitchResult r = touch_switch(game_dir, 3, Before::Nothing);
    check(r.used && r.clicks == 4, "he clicks until the switch has worked, clicks: " + std::to_string(r.clicks));
    check(r.result == AutopilotResult::Done, "and goes on after that");
    const SwitchResult dead = touch_switch(game_dir, 1000, Before::Nothing);
    check(dead.result == AutopilotResult::Stuck, "a switch that never works stops the run in this step");
}

// A sleeping water gargoyle stood before that switch and covered every point of it he clicks on.
SACRED_TEST_DATA(autopilot_strikes_the_foe_before_the_switch) {
    const SwitchResult r = touch_switch(game_dir, 0, Before::Foe);
    check(r.strikes == 3, "he strikes the foe that hides it, strikes: " + std::to_string(r.strikes));
    check(r.used && r.result == AutopilotResult::Done, "then he uses the switch");
}

// In 26_bibliothek the foes drew him 40 cells along the cellar. The step "gate" compared with the cell where it had
// last run itself, took that for the teleport, and he looked for the next gate in the wrong place (seed 2, SAC-7759).
SACRED_TEST_DATA(autopilot_fight_is_no_teleport) {
    const Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.exe_path_search = true;
    cfg.sector_functions = false;
    game::GameSession s(vfs, cfg);
    const interact::Interaction in(s);
    s.load_all();
    for (game::Creature& c : s.population().creatures()) c.gone = true;
    s.population().compact();
    FoeView v(s);
    v.talks = &in;
    game::Creature orc;
    orc.type = 76;
    orc.hostile = true;
    v.foe = s.population().add_creature(orc).id;
    s.combat().ensure(v.foe)->phase = game::CreatureFight::Phase::Engaged;
    s.combat().ensure(v.foe)->health = 1000;
    // The hero on this cell and the orc beside him, or far off; then a few looks of the autopilot.
    Autopilot pilot({parse_route("probe", "limit 600\ngate 3300 2527 100 100\n")}, "", [](const std::string&) {});
    const auto looks = [&](int x, bool fight) {
        s.game().place_hero({x, 2527, 0});
        for (game::Creature& c : s.population().creatures())
            c.x = game::cell_center_units(fight ? x + 1 : 10), c.y = game::cell_center_units(2527);
        --s.combat().ensure(v.foe)->health;  // his blows land, else he turns to the gate after twenty
        for (int i = 0; i < 40; ++i) {
            v.draw();
            pilot.frame(v);
        }
    };
    constexpr bool kFight = true;
    looks(3237, !kFight);
    for (int x = 3238; x < 3280; ++x) looks(x, kFight);
    looks(3280, !kFight);
    check(pilot.result() == AutopilotResult::Running, "42 cells on in a fight: the gate is still to come");
    looks(3380, kFight);
    looks(3281, kFight);
    looks(3281, !kFight);
    check(pilot.result() == AutopilotResult::Running, "through the gate and back in a fight: still to come");
    looks(3380, !kFight);
    check(pilot.result() == AutopilotResult::Done, "100 cells from one look to the next: that is the teleport");
}

SACRED_TEST(autopilot_showcase_window) {
    Tile t;
    check(parse_tile("1280,0,640,500", t) && t.x == 1280 && t.w == 640 && t.h == 500, "Kachel lesen");
    check(!parse_tile("1,2,3", t) && !parse_tile("1,2,0,5", t) && !parse_tile("1,2,3,4x", t), "falsche Kachel");
#ifdef _WIN32
    // Unsichtbar angelegt: Lage, Stil und dass sie dort bleibt.
    const RECT tile{40, 60, 40 + 700, 60 + 520};
    Window w("autopilot-test", 100, 100, false, &tile);
    RECT r = {};
    GetWindowRect(w.handle(), &r);
    const LONG ex = GetWindowLongA(w.handle(), GWL_EXSTYLE);
    check(r.left == tile.left && r.top == tile.top && r.right == tile.right && r.bottom == tile.bottom,
          "Außenmaß ist die Kachel");
    check((ex & WS_EX_NOACTIVATE) != 0 && (ex & WS_EX_TOPMOST) == 0, "ohne Fokus, nicht dauerhaft oben");
    check((ex & WS_EX_APPWINDOW) != 0, "steht trotzdem in der Taskleiste");
    check(!IsWindowVisible(w.handle()), "im Test unsichtbar");
    check(w.width() > 600 && w.width() < 700 && w.height() > 440 && w.height() < 520, "Zeichenfläche ohne Rahmen");
    w.set_borderless();
    w.set_windowed(1920, 1080);
    GetWindowRect(w.handle(), &r);
    check(r.left == tile.left && r.right == tile.right && r.bottom == tile.bottom, "kein Moduswechsel verschiebt sie");
    check(!w.mouse_clipped(), "keine Maus gefangen");
    // + und - als Nachrichten an das versteckte Fenster: Haupttastatur und Ziffernblock, ohne Tastenwiederholung.
    const LPARAM repeat = LPARAM(1) << 30;
    for (const WPARAM key : {WPARAM(VK_OEM_PLUS), WPARAM(VK_ADD), WPARAM(VK_ADD), WPARAM(VK_SUBTRACT)}) {
        PostMessageA(w.handle(), WM_KEYDOWN, key, 0);
        PostMessageA(w.handle(), WM_KEYUP, key, 0);  // angetippt zwischen zwei Bildern
    }
    PostMessageA(w.handle(), WM_KEYDOWN, VK_OEM_PLUS, repeat);
    PostMessageA(w.handle(), WM_KEYDOWN, VK_OEM_MINUS, 0);
    w.pump_messages();
    check(w.take_plus_minus() == 1 && w.take_plus_minus() == 0, "drei Drücke +, zwei -, die Wiederholung zählt nicht");
#endif  // Lage, Stil und Nachrichten des Fensters prüft nur der Win32-Pfad
}

SACRED_TEST(autopilot_showcase_speed) {
    int speed = 1;
    std::string steps;
    for (int i = 0; i < 9; ++i, speed = showcase_speed_step(speed, 1)) steps += showcase_speed_caption(speed) + " ";
    check(steps == "1x 2x 4x 8x 16x 32x 64x 128x max " && showcase_speed_step(speed, 1) == kShowcaseUnlocked,
          "+ verdoppelt bis 128x, dann max: " + steps);
    check(showcase_speed_step(kShowcaseUnlocked, -1) == 128 && showcase_speed_step(1, -1) == 1, "- halbiert");
    check(showcase_speed_step(3, 1) == 4 && showcase_speed_step(3, -1) == 2, "von 3x auf die Stufen");

    int n = 0;
    check(parse_showcase_speed("1", n) && n == 1 && parse_showcase_speed("128", n) && n == 128 &&
              parse_showcase_speed("max", n) && n == kShowcaseUnlocked,
          "-showcase-speed 1, 128 und max");
    bool refused = true;
    for (const char* bad : {"", "0", "129", "-1", "2x", "4.5", "MAX", "99999999999"})
        refused = refused && !parse_showcase_speed(bad, n);
    check(refused, "alles andere wird abgelehnt");

    const double frame = 1.0 / 60.0;
    const auto near_to = [](double a, double b) { return std::fabs(a - b) < 1e-9; };
    ShowcaseTempo t;
    check(near_to(t.wait_until(0, false, false), frame) && near_to(t.wait_until(frame, false, false), 2 * frame),
          "1x: ein Bild je 1/60 s");
    check(t.draws(1.0, false, false, false) && t.draws(1.001, false, false, false), "1x zeichnet jedes Bild");
    check(near_to(t.wait_until(10.0, false, false), 10.0), "weit zurück: die Uhr wird nachgestellt");
    check(near_to(t.wait_until(10.0, true, false), 10.0 + frame / kShowcaseFilmSpeed), "Film ohne Ton 16x");

    t.press(2);
    // Ein Bild beginnt bei begin und ist cost Sekunden später fertig.
    const auto picture = [&t](double begin, double cost, bool forced = false) {
        const bool drawn = t.draws(begin, false, false, forced);
        t.wait_until(begin + (drawn ? cost : 0), false, false);
        return drawn;
    };
    check(t.speed() == 4 && picture(20.0, 0.001) && !picture(20.007, 0.001) && picture(20.0081, 0.001),
          "ab 4x erst 7 ms nach dem Ende eines Bildes das nächste");
    check(picture(20.010, 0.001, true), "ein gebrauchtes Bild kommt immer");
    check(picture(21.0, 0.014) && !picture(21.016, 0.014) && !picture(21.041, 0.014) && picture(21.0421, 0.014),
          "ein teures Bild (14 ms): die doppelte Zeit Pause, nicht jedes Bild");
    check(picture(22.0, 3.0) && picture(25.0 + kShowcaseMaxDrawGap, 0.001), "die Pause hat eine Obergrenze");
    t.press(100);
    check(t.speed() == kShowcaseUnlocked && near_to(t.wait_until(30.0, false, false), 30.0), "max wartet nicht");
    check(near_to(t.wait_until(30.0, false, true), 30.0 + frame) && t.draws(30.001, false, true, false) &&
              t.draws(30.002, false, true, false),
          "das Schlussbild läuft auch bei max in Echtzeit");
    t.press(-100);
    check(t.speed() == 1, "- führt zurück auf 1x");

    ShowcaseTempo loud(1, true);
    loud.press(3);
    check(loud.speed() == 1 && near_to(loud.wait_until(0, true, false), frame),
          "mit Ton weder Tempotasten noch Film-Zeitraffer");
}

// Der ganze Lauf. Nur im normalen Release-Build: unter ASan und im Debug-Heap dauerte er zu lang.
#if defined(_WIN32) && !defined(__SANITIZE_ADDRESS__) && !defined(_DEBUG)
SACRED_TEST_DATA(autopilot_playthrough) {
    const std::string exe = exe_directory() + "\\sacred.exe";
    if (!file_exists(exe)) {
        check(false, "sacred.exe fehlt neben dem Testprogramm (tools/build.py)");
        return;
    }
    const std::string out = exe_directory() + "\\..\\autopilot-test";
    std::string cmd = "\"" + exe + "\" -autopilot -data \"" + game_dir + "\" -routes \"" + route_dir() +
                      "\" -autopilot-out \"" + out + "\"";
    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    // The whole way takes over an hour: the case ends where the pre-push gate does (tools/autopilot.py --if-data),
    // SACRED_PLAY_ALL=1 plays on to the last route.
    const bool cut = !std::getenv("SACRED_PLAY_ALL") && !std::getenv("SACRED_PLAY_TO");
    if (cut) SetEnvironmentVariableA("SACRED_PLAY_TO", "28_luft");
    const BOOL started = CreateProcessA(nullptr, &cmd[0], nullptr, nullptr, FALSE, BELOW_NORMAL_PRIORITY_CLASS, nullptr,
                                        nullptr, &si, &pi);
    if (cut) SetEnvironmentVariableA("SACRED_PLAY_TO", nullptr);
    if (!started) {
        check(false, "sacred.exe ließ sich nicht starten");
        return;
    }
    DWORD code = 124;
    if (WaitForSingleObject(pi.hProcess, 10800000) == WAIT_OBJECT_0)
        GetExitCodeProcess(pi.hProcess, &code);
    else
        TerminateProcess(pi.hProcess, 124);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    bool gap = false;
    for (const RouteSection& s : load_routes(route_dir()))
        for (const RouteStep& step : s.steps) gap = gap || step.verb == "gap";
    const int want = int(gap ? AutopilotResult::KnownGap : AutopilotResult::Done);
    std::string last;
    if (file_exists(out + "\\autopilot.txt")) {
        const std::vector<uint8_t> bytes = read_file(out + "\\autopilot.txt");
        const std::string text(bytes.begin(), bytes.end());
        if (int(code) != want) std::printf("%s", text.c_str());
        // Größtes n, für das alle Schritte S1 bis Sn aus docs/plan.md in fertigen Abschnitten liegen
        // (tools/progress.py zeigt es).
        std::set<int> passed;
        for (size_t i = text.find("fertig ("); i != std::string::npos; i = text.find("fertig (", i + 1)) {
            const std::string list = text.substr(i, text.find(')', i) - i);
            for (size_t k = list.find('S'); k != std::string::npos; k = list.find('S', k + 1))
                passed.insert(std::atoi(list.c_str() + k + 1));
        }
        int reached = 0;
        while (passed.count(reached + 1)) ++reached;
        // Der Plan zählt bis S10; was danach kommt (S11), steht in docs/durchspielen.md.
        sacred::test::progress("autopilot_step", (std::min)(reached, 10), 10);
        const size_t at = text.rfind("Ende: ");
        if (at != std::string::npos) last = text.substr(at, text.find('\n', at) - at);
    }
    check(int(code) == want, "Autopilot kommt so weit wie vermerkt (Code " + std::to_string(code) + ") " + last);
}
#endif
