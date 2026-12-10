// Lua-Skripte der Mods in sacred (engine/mods/mod_scripts, mod.ini script/api, Launcher-Liste). Der Lua-Host selbst
// ist in test_lua_host.cpp geprüft. Testdateien entstehen im Temp-Ordner, Spieldaten braucht nichts davon.
#include <windows.h>

#include <algorithm>
#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "launcher_logic.h"
#include "mods/mod_scripts.h"
#include "mods/mod_set.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::string temp_dir(const char* name) {
    char tmp[MAX_PATH];
    GetTempPathA(MAX_PATH, tmp);
    const std::string base = path_join(tmp, name);
    CreateDirectoryA(base.c_str(), nullptr);
    return base;
}

void write_text(const std::string& path, const std::string& text) {
    const size_t cut = path.find_last_of("\\/");
    if (cut != std::string::npos) {
        const std::string dir = path.substr(0, cut);
        for (size_t i = 3; i <= dir.size(); ++i)
            if (i == dir.size() || dir[i] == '\\' || dir[i] == '/') CreateDirectoryA(dir.substr(0, i).c_str(), nullptr);
    }
    write_file(path, std::vector<uint8_t>(text.begin(), text.end()));
}

void remove_tree(const std::string& dir) {
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(path_join(dir, "*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const std::string n = fd.cFileName;
            if (n == "." || n == "..") continue;
            const std::string p = path_join(dir, n);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                remove_tree(p);
            else
                DeleteFileA(p.c_str());
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryA(dir.c_str());
}

std::string repo_dir() {
    return path_join(exe_directory(), "..\\..");
}

// Legt einen Mod an: mod.ini mit den Feldern, dazu main.lua, wenn script_text nicht leer ist.
void make_mod(const std::string& mods, const std::string& folder, const std::string& ini_fields,
              const std::string& script_text) {
    write_text(path_join(mods, folder + "\\mod.ini"), "[mod]\nname = " + folder + "\n" + ini_fields);
    if (!script_text.empty()) write_text(path_join(mods, folder + "\\main.lua"), script_text);
}

// Als erste Variable eines Falls: prüft nach dem Zerstören aller ModScripts des Falls, dass keine Lua-Maschine
// Speicher behalten hat.
struct Released {
    Released() { check(re::LuaHost::total_memory_in_use() == 0, "vor dem Fall ist kein Lua-Speicher belegt"); }
    ~Released() { check(re::LuaHost::total_memory_in_use() == 0, "alle Lua-Maschinen des Falls sind freigegeben"); }
    Released(const Released&) = delete;
    Released& operator=(const Released&) = delete;
};

bool contains_line(const std::vector<std::string>& lines, const std::string& part) {
    return std::any_of(lines.begin(), lines.end(),
                       [&part](const std::string& l) { return l.find(part) != std::string::npos; });
}

}  // namespace

// Der Lua-Beispiel-Mod aus mods-example/: lädt, antwortet auf beide Ereignisse, ist bei gleicher Saat reproduzierbar.
SACRED_TEST(mods_requires_incompatible) {
    const auto mod = [](const char* folder, const char* version, const char* needs, const char* clashes) {
        ModInfo m;
        m.folder = m.name = folder;
        m.version = version;
        m.needs = needs;
        m.clashes = clashes;
        return m;
    };
    const auto names = [](const std::vector<ModInfo>& v) {
        std::string s;
        for (const ModInfo& m : v) s += m.folder + " ";
        return s;
    };
    // base steht über addon: sie rückt darunter, addon gewinnt.
    std::vector<ModInfo> v = {mod("base", "1.2", "", ""), mod("other", "", "", ""), mod("addon", "", "Base>=1.2", "")};
    check(resolve_dependencies(v).empty() && names(v) == "other addon base ",
          "Voraussetzung rückt darunter: " + names(v));
    // Zu alte Voraussetzung, Folgefall, Unverträglichkeit in beide Richtungen (der untere entfällt).
    v = {mod("x", "", "", ""),         mod("y", "", "", "x"), mod("old", "1.0", "", ""),
         mod("a", "", "old>=1.1", ""), mod("b", "", "a", ""), mod("c", "", "gone", "")};
    const std::vector<ModProblem> p = resolve_dependencies(v);
    check(names(v) == "x old " && p.size() == 4, "übrig: " + names(v));
    check(p[0].mod == "y" && p[0].clash && p[0].other == "x" && p[1].other == "old>=1.1", "Gründe benannt");
    // Kreis: beide da, Reihenfolge darf wechseln, aber nichts hängt oder geht verloren.
    v = {mod("p", "", "q", ""), mod("q", "", "p", "")};
    check(resolve_dependencies(v).empty() && v.size() == 2, "Kreis bleibt vollständig");
}

SACRED_TEST(lua_mod_example) {
    Released released;
    const std::string mods = path_join(repo_dir(), "mods-example");
    const auto set = ModSet::load("", mods);
    size_t lua_index = set->mods().size();
    for (size_t i = 0; i < set->mods().size(); ++i)
        if (set->mods()[i].folder == "lua-beispiel") lua_index = i;
    check(lua_index < set->mods().size(), "lua-beispiel steht in mods-example/load_order.txt und lädt");
    if (lua_index == set->mods().size()) return;
    const ModInfo& info = set->mods()[lua_index];
    check(info.script == "main.lua" && info.api == kLuaApiVersion && !info.description.empty() &&
              info.script_status() == re::ScriptStatus::Ok && compare_versions(info.min_engine, kEngineVersion) <= 0,
          "mod.ini mit script, api, Beschreibung");

    auto run = [&](uint32_t seed) {
        const auto scripts = ModScripts::load(*set, seed);
        check(scripts->running() == 1 && scripts->stopped() == 0, "ein Skript läuft");
        scripts->game_start();
        for (int i = 0; i < 2000; ++i) scripts->frame(0.02);
        return scripts->output();
    };
    const std::vector<std::string> a = run(7), b = run(7), c = run(8);
    check(a.size() == 3, "ein Satz beim Start, je ein Satz nach 1000 und 2000 Bildern");
    check(contains_line(a, "Das Spiel beginnt (api 1)") && contains_line(a, "1000 Bilder in 20.0 s") &&
              contains_line(a, "2000 Bilder in 40.0 s"),
          "Ausgabe des Beispiel-Mods");
    check(a == b, "gleiche Saat, gleiche Ausgabe");
    check(a != c, "andere Saat, andere Würfel");
}

SACRED_TEST(lua_mod_scripts_rules) {
    Released released;
    const std::string base = temp_dir("sacred_lua_mods");
    remove_tree(base);
    CreateDirectoryA(base.c_str(), nullptr);
    const std::string mods = path_join(base, "mods");
    const std::string order = "# test\nneu\ngut\nohne_api\nkaputt\nschleife\nzu_neu\ndaten\n";
    write_text(path_join(mods, "load_order.txt"), order);
    // unten zuerst: daten, zu_neu (wird übersprungen), schleife, kaputt, ohne_api, gut, neu
    make_mod(mods, "daten", "version = 1\n", "");
    make_mod(mods, "zu_neu", "script = main.lua\napi = 2\n", "engine.log('darf nie laufen')");
    make_mod(mods, "schleife", "script = main.lua\napi = 1\n",
             "engine.register_handler('on_frame', function() while true do end end)");
    make_mod(mods, "kaputt", "script = main.lua\napi = 1\n",
             "engine.register_handler('on_frame', function() error('oops') end)");
    make_mod(mods, "ohne_api", "script = main.lua\n", "engine.log('darf nie laufen')");
    make_mod(mods, "gut", "script = main.lua\napi = 1\n",
             "engine.register_handler('on_frame', function(dt) engine.log('gut ' .. dt) end)\n"
             "engine.register_handler('on_game_start', function() engine.log('gut start') end)");
    make_mod(mods, "neu", "script = main.lua\napi = 1\n",
             "engine.register_handler('on_frame', function() engine.log('neu') end)");
    write_text(path_join(mods, "daten\\main.lua"), "engine.log('Datenmod ohne script in mod.ini: darf nie laufen')");

    const auto set = ModSet::load("", mods);
    check(set->mods().size() == 6, "zu_neu nimmt nicht teil (zu neue api), die anderen sechs sind aktiv");
    check(std::any_of(set->skipped().begin(), set->skipped().end(),
                      [](const std::string& s) {
                          return s.find("zu_neu") != std::string::npos && s.find("Lua API 2") != std::string::npos;
                      }),
          "Grund steht in skipped(): braucht Lua API 2");

    const auto scripts = ModScripts::load(*set, 1);
    check(scripts->running() == 4, "neu, gut, kaputt und schleife laden (laufen zunächst)");
    check(contains_line(scripts->messages(), "ohne_api") && contains_line(scripts->messages(), "api version"),
          "script ohne api wird gemeldet");
    check(scripts->stopped() == 1, "nur ohne_api ist nicht gestartet");
    check(!contains_line(scripts->output(), "darf nie laufen"),
          "Skripte ohne passende api oder ohne script laufen nicht");

    scripts->game_start();
    check(contains_line(scripts->output(), "gut start"), "on_game_start erreicht den Mod");
    const size_t called = scripts->emit("on_frame", {re::LuaValue::make_number(0.5)});
    check(called == 2, "on_frame: gut und neu laufen durch, schleife und kaputt scheitern: " + std::to_string(called));
    check(scripts->running() == 2 && scripts->stopped() == 3,
          "schleife und kaputt sind gestoppt, die beiden anderen laufen");
    check(contains_line(scripts->messages(), "kaputt gestoppt") && contains_line(scripts->messages(), "oops") &&
              contains_line(scripts->messages(), "schleife gestoppt") &&
              contains_line(scripts->messages(), "Befehlsgrenze"),
          "beide Fehler gemeldet");
    // Reihenfolge: der oberste Mod (neu) zuletzt.
    std::vector<std::string> frame_lines;
    for (const std::string& l : scripts->output())
        if (l == "gut: gut 0.5" || l == "neu: neu") frame_lines.push_back(l);
    check(frame_lines.size() == 2 && frame_lines[0] == "gut: gut 0.5" && frame_lines[1] == "neu: neu",
          "der unterste Mod zuerst, der oberste zuletzt");
    const size_t before = scripts->messages().size();
    scripts->frame(0.02);
    scripts->frame(0.02);
    check(scripts->messages().size() == before, "gestoppte Mods melden sich nicht noch einmal");
    remove_tree(base);
}

// Launcher: die Liste kennt script und api, markiert zu neue api als nicht ladbar und nennt Probleme.
SACRED_TEST(lua_mod_launcher_list) {
    Released released;
    const std::string base = temp_dir("sacred_lua_launcher");
    remove_tree(base);
    CreateDirectoryA(base.c_str(), nullptr);
    write_text(path_join(base, "load_order.txt"), "ok\nzu_neu\nohne_api\ndaten\n");
    make_mod(base, "ok", "description = Zeigt etwas\nscript = main.lua\napi = 1\n", "x = 1");
    make_mod(base, "zu_neu", "script = main.lua\napi = 99.1\n", "x = 1");
    make_mod(base, "ohne_api", "script = main.lua\n", "x = 1");
    make_mod(base, "daten", "min_engine = 0.15\n", "");
    const std::vector<launcher::LauncherMod> list = launcher::scan_mods(base);
    check(list.size() == 4, "vier Mods in der Liste");
    if (list.size() != 4) return;
    check(list[0].script == "main.lua" && list[0].api == "1" && list[0].description == "Zeigt etwas" &&
              !list[0].too_new() && list[0].script_problem().empty(),
          "Mod mit Skript: Beschreibung, script, api, ladbar");
    check(list[1].api_too_new() && list[1].too_new() && list[1].script_problem() == "needs Lua API 99.1 (this is 1)",
          "zu neue api: nicht ladbar, Text für die Liste");
    check(!list[2].api_too_new() && !list[2].too_new() && !list[2].script_problem().empty(),
          "script ohne api: lädt mit Daten, Skript nicht, Problem benannt");
    check(!list[3].too_new() && list[3].script.empty() && list[3].script_problem().empty(), "Datenmod unverändert");
    // Konflikte: die Engine nimmt zu_neu nicht auf, der Launcher rechnet es wie die Engine.
    const auto set = ModSet::load_lines("", base, {"ok", "zu_neu"}, "test");
    check(set->mods().size() == 1 && set->skipped().size() == 1, "load_lines überspringt den Mod mit zu neuer api");
    remove_tree(base);
}
