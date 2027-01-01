// The whole playthrough of the autopilot with sacred.exe beside this test program (docs/durchspielen.md). It is a
// file of its own because tests/CMakeLists.txt links it last: the run takes about nine minutes, and a case registered
// after it would report its failure only then.
#include "platform/os.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "flow/autopilot.h"
#include "playthrough_routes.h"

using namespace sacred;
using namespace sacred::flow;
using sacred::test::check;
using sacred::test::route_dir;

// Only in the normal Release build: under ASan and with the debug heap it took too long.
#if defined(_WIN32) && !defined(__SANITIZE_ADDRESS__) && !defined(_DEBUG)
SACRED_TEST_DATA(autopilot_playthrough) {
    const std::string exe = re::executable_dir() + "\\sacred.exe";
    if (!file_exists(exe)) {
        check(false, "sacred.exe fehlt neben dem Testprogramm (tools/build.py)");
        return;
    }
    const std::string out = re::executable_dir() + "\\..\\autopilot-test";
    std::string cmd = "\"" + exe + "\" -autopilot -data \"" + game_dir + "\" -routes \"" + route_dir() +
                      "\" -autopilot-out \"" + out + "\"";
    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    // The whole way takes over an hour: the case ends where the pre-push gate does (tools/autopilot.py --if-data),
    // SACRED_PLAY_ALL=1 plays on to the last route. tools/build.py hands the gate's end (GATE_END in
    // tools/autopilot.py) over as SACRED_PLAY_TO, so only a run of this program alone depends on the value below.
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
