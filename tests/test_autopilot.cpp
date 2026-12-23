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

#include "check.h"
#include "core/file.h"
#include "flow/autopilot.h"
#include "flow/showcase.h"
#include "game/game.h"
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
    bool refused = true;
    for (const char* cheat : {"tp 1 2", "spawn 76 1 2", "attack", "give 5", "setvar a 1", "load 6", "save 6",
                              "cell 1 2", "cam 1 2", "follow", "zoom 2", "skip", "quit"})
        refused = refused && rejects(cheat);
    check(refused, "Teleport, Spawn, Geschenke, gesetzter Zustand und Laden eines Platzes sind keine Befehle");
    check(rejects("walk 1") && rejects("answer") && !rejects("walk 1 2 # Kommentar"), "Zahl der Werte wird geprüft");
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
        check(false, "sacred.exe fehlt neben dem Testprogramm (tools/build.ps1)");
        return;
    }
    const std::string out = exe_directory() + "\\..\\autopilot-test";
    std::string cmd = "\"" + exe + "\" -autopilot -data \"" + game_dir + "\" -routes \"" + route_dir() +
                      "\" -autopilot-out \"" + out + "\"";
    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessA(nullptr, &cmd[0], nullptr, nullptr, FALSE, BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si,
                        &pi)) {
        check(false, "sacred.exe ließ sich nicht starten");
        return;
    }
    DWORD code = 124;
    if (WaitForSingleObject(pi.hProcess, 2700000) == WAIT_OBJECT_0)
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
