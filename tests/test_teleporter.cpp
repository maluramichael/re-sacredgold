// Teleporter rows of the internal menu (docs/module-ui.md "Internes Menü"): the list built from the game data, a jump
// into every place of it, and the whole way through the real program with key messages to its window.
#ifdef _WIN32
#include <windows.h>
#endif

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "flow/places.h"
#include "flow/teleport.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "interact/interaction.h"

using namespace sacred;
using sacred::test::check;

SACRED_TEST(teleporter_list) {
    using flow::PlaceGroup;
    // A main world of three sectors in two areas with the first waystone in one of them, and two separate blocks.
    const std::vector<flow::SectorPoint> sectors = {{52, 38, 7}, {53, 38, 7}, {54, 38, 9}, {10, 10, 0}, {80, 80, 0}};
    const std::vector<flow::NamedPosition> positions = {
        {"pos_guard", 10 * 64 + 1, 10 * 64 + 1}, {"tpreinzHQ_2", 10 * 64 + 5, 10 * 64 + 6}, {"tpreinz_HQ_9", 647, 647}};
    const std::vector<flow::Place> p = flow::build_places(sectors, positions);
    check(p.size() == 5, "a waystone, two areas, two blocks: " + std::to_string(p.size()));
    if (p.size() != 5) return;
    check(p[0].group == PlaceGroup::Waystone && p[0].name == "Waystone 1" && p[0].x == 3357 && p[0].y == 2459,
          "the waystone of the world map inside the main world");
    check(p[1].group == PlaceGroup::Surface && p[1].name == "Area 7" && p[2].name == "Area 9", "areas by number");
    check(p[3].group == PlaceGroup::Interior && p[3].name == "HQ_2" && p[3].x == 645 && p[3].y == 646,
          "a block is named after its arrival, the first by name: " + p[3].name);
    check(p[4].name == "unnamed 80,80" && p[4].x == 80 * 64 + 32, "a block without a position keeps its sector");

    // Free spot: a pocket of nine cells is passed over, the field 20 cells further is taken.
    const auto ground = [](int x, int y) {
        return (x >= 0 && x < 3 && y >= 0 && y < 3) || (x >= 20 && x < 40 && y < 9 && y >= 0);
    };
    int x = 1, y = 1;
    check(flow::free_spot(ground, x, y) && x == 20 && ground(x, y), "free spot: " + std::to_string(x));
    x = 500, y = 500;
    check(!flow::free_spot(ground, x, y, 30) && x == 500, "nothing near: the cell stays");
}

// Every place once: the hero lands on ground of a sector that exists, and the game runs on there.
SACRED_TEST_DATA(teleporter_every_place_loads) {
    const Vfs vfs(game_dir, "");
    const std::vector<flow::Place> places = flow::load_places(vfs);
    check(places.size() > 180, "places from the game data: " + std::to_string(places.size()));
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.seed = 1;
    auto s = std::make_unique<game::GameSession>(vfs, cfg);
    interact::Interaction in(*s);
    s->load_all();
    std::string failed;
    for (const flow::Place& p : places) {
        bool ok = false;
        std::string why = "no free spot";
        try {
            if (flow::arrive(*s, p.x, p.y)) {
                for (int i = 0; i < 3; ++i) s->update(0.05), in.update(0.05);
                const game::Hero& h = s->game().hero();
                ok = s->terrain().walkable(h.cell_x(), h.cell_y(), h.floor);
                why = "not on free ground after a step";
                const int off = (std::max)(std::abs(h.cell_x() - p.x), std::abs(h.cell_y() - p.y));
                // Blocks of sectors lie at least one sector apart: closer than that the hero is still in his own.
                ok = ok && off < 64;
                if (off >= 64) why = "landed " + std::to_string(off) + " cells away";
            }
        } catch (const std::exception& e) {
            why = e.what();
        }
        if (!ok) failed += "\n  " + p.name + " " + std::to_string(p.x) + "," + std::to_string(p.y) + ": " + why;
    }
    check(failed.empty(), "places that do not load:" + failed);
    std::printf("%zu places loaded\n", places.size());
    // "Everything" for the hero after the jump.
    const uint64_t gold = s->character().inventory().gold();
    flow::give_everything(*s);
    check(s->character().level() == 50 && s->character().inventory().gold() == gold + 1000000 && s->cheated(),
          "everything: level 50, a million gold, the cheat mark: level " + std::to_string(s->character().level()));
}

#ifdef _WIN32
namespace {

struct Game {
    PROCESS_INFORMATION pi = {};
    HWND window = nullptr;
    std::string log;

    Game() = default;
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;
    Game(Game&&) = delete;
    Game& operator=(Game&&) = delete;
    ~Game() {
        if (!pi.hProcess) return;
        if (WaitForSingleObject(pi.hProcess, 0) != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 124);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    bool alive() const { return WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT; }
    std::string text() const {
        if (!file_exists(log)) return {};
        const std::vector<uint8_t> b = read_file(log);
        return std::string(b.begin(), b.end());
    }
    // Waits until the log holds `what` at least `times` times.
    bool wait_for(const std::string& what, int times = 1) const {
        for (int i = 0; i < 1200 && alive(); ++i, Sleep(100)) {
            const std::string t = text();
            int n = 0;
            for (size_t at = t.find(what); at != std::string::npos; at = t.find(what, at + 1)) ++n;
            if (n >= times) return true;
        }
        return false;
    }
    // A key as the player presses it: F10 is a system key and arrives as WM_SYSKEYDOWN and WM_SYSKEYUP.
    void key(int vk, int repeats = 0) const {
        const bool sys = vk == VK_F10;
        PostMessageA(window, sys ? WM_SYSKEYDOWN : WM_KEYDOWN, WPARAM(vk), 1);
        for (int i = 0; i < repeats; ++i, Sleep(150))  // held down: Windows repeats it
            PostMessageA(window, sys ? WM_SYSKEYDOWN : WM_KEYDOWN, WPARAM(vk), 1 | (1 << 30));
        Sleep(150);
        PostMessageA(window, sys ? WM_SYSKEYUP : WM_KEYUP, WPARAM(vk), LPARAM(0xC0000001u));
        Sleep(150);
    }
};

BOOL CALLBACK find_window(HWND w, LPARAM p) {
    Game& g = *reinterpret_cast<Game*>(p);
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (pid != g.pi.dwProcessId || GetWindow(w, GW_OWNER) || !IsWindowVisible(w)) return TRUE;
    g.window = w;
    return FALSE;
}

}  // namespace

// From the main menu and from a level, with key messages only. The log tells what happened.
SACRED_TEST_DATA(app_internal_menu_teleports) {
    const std::string exe = re::executable_dir() + "\\sacred.exe";
    if (!file_exists(exe)) {
        check(false, "sacred.exe is missing next to the test (tools/build.py)");
        return;
    }
    Game g;
    g.log = re::executable_dir() + "\\sacred.log";
    const std::string ini = re::executable_dir() + "\\teleport-test.ini";
    std::remove(g.log.c_str());
    if (!re::write_file(ini, std::string("cheats = 1\n"))) {
        check(false, "write the teleporter test settings");
        return;
    }
    std::string cmd = "\"" + exe + "\" -data \"" + game_dir + "\" -ini \"" + ini + "\" -no-intro -menulang en";
    SetEnvironmentVariableA("SACRED_MENU_TEST", "1");
    SetEnvironmentVariableA("SACRED_BACKGROUND", "1");
    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    const BOOL started = CreateProcessA(nullptr, &cmd[0], nullptr, nullptr, FALSE, BELOW_NORMAL_PRIORITY_CLASS, nullptr,
                                        nullptr, &si, &g.pi);
    SetEnvironmentVariableA("SACRED_MENU_TEST", nullptr);
    if (!started) {
        check(false, "sacred.exe did not start");
        return;
    }
    const bool menu = g.wait_for("Musik: ");  // the main menu plays its music
    for (int i = 0; menu && !g.window && i < 100; ++i, Sleep(100)) EnumWindows(find_window, LPARAM(&g));
    if (!g.window) {
        check(false, "no main menu window:\n" + g.text());
        return;
    }
    Sleep(1000);
    // F10, two tabs back (Cheats is the second to last), four rows down (Jump), Enter: a new game at the first
    // waystone.
    g.key(VK_F10);
    check(g.wait_for("Teleporter: "), "F10 opens the menu in the main menu and reads the places");
    Sleep(1000);  // the first frame of the menu takes long: a key released within it would be lost
    for (int i = 0; i < 2; ++i) g.key(VK_PRIOR);
    for (int i = 0; i < 4; ++i) g.key(VK_DOWN);
    g.key(VK_RETURN);
    check(g.wait_for("Teleporter: Waystone 1 3357,2459 -> "), "jump from the main menu");
    check(g.wait_for("Sitzung: Spiel läuft"), "the game runs");
    Sleep(2000);
    // In the level: F10 again (same tab and row), up to Where, one to the right (areas of the world), down to Jump.
    g.key(VK_F10, 8);
    Sleep(1000);
    for (int i = 0; i < 4; ++i) g.key(VK_UP);
    g.key(VK_RIGHT);
    for (int i = 0; i < 4; ++i) g.key(VK_DOWN);
    g.key(VK_RETURN);
    check(g.wait_for("Teleporter: Area "), "jump in the level: held F10 opened the menu once and it stayed open");
    Sleep(1000);
    check(g.alive(), "the game is still running");
    PostMessageA(g.window, WM_CLOSE, 0, 0);
    const bool closed = WaitForSingleObject(g.pi.hProcess, 60000) == WAIT_OBJECT_0;
    check(closed, "the window closes");
    const std::string log = g.text();
    check(log.find("Auto-Save: Platz") == std::string::npos, "a jumped session writes no save of its own");
    std::remove(ini.c_str());
}
#endif
