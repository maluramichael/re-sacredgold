// Autopilot (engine/flow/autopilot.h, docs/durchspielen.md): Routen enthalten nur Befehle eines Spielers, Ablauf von
// Ende, Hänger und vermerkter Lücke gegen eine Attrappe, Fensterlage des Schaufensters (unsichtbar) und, mit
// Spieldaten, der ganze Lauf mit sacred.exe neben diesem Testprogramm.
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "flow/autopilot.h"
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

SACRED_TEST(autopilot_showcase_window) {
    Tile t;
    check(parse_tile("1280,0,640,500", t) && t.x == 1280 && t.w == 640 && t.h == 500, "Kachel lesen");
    check(!parse_tile("1,2,3", t) && !parse_tile("1,2,0,5", t) && !parse_tile("1,2,3,4x", t), "falsche Kachel");
    // Unsichtbar angelegt: Lage, Stil und dass sie dort bleibt.
    const RECT tile{40, 60, 40 + 700, 60 + 520};
    Window w("autopilot-test", 100, 100, false, &tile);
    RECT r = {};
    GetWindowRect(w.handle(), &r);
    const LONG ex = GetWindowLongA(w.handle(), GWL_EXSTYLE);
    check(r.left == tile.left && r.top == tile.top && r.right == tile.right && r.bottom == tile.bottom,
          "Außenmaß ist die Kachel");
    check((ex & WS_EX_NOACTIVATE) != 0 && (ex & WS_EX_TOPMOST) == 0, "ohne Fokus, nicht dauerhaft oben");
    check(!IsWindowVisible(w.handle()), "im Test unsichtbar");
    check(w.width() > 600 && w.width() < 700 && w.height() > 440 && w.height() < 520, "Zeichenfläche ohne Rahmen");
    w.set_borderless();
    w.set_windowed(1920, 1080);
    GetWindowRect(w.handle(), &r);
    check(r.left == tile.left && r.right == tile.right && r.bottom == tile.bottom, "kein Moduswechsel verschiebt sie");
    check(!w.mouse_clipped(), "keine Maus gefangen");
}

// Der ganze Lauf. Nur im normalen Release-Build: unter ASan und im Debug-Heap dauerte er zu lang.
#if !defined(__SANITIZE_ADDRESS__) && !defined(_DEBUG)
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
    if (WaitForSingleObject(pi.hProcess, 900000) == WAIT_OBJECT_0)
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
