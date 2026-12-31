// The launcher of this game (launcher/sacred.h; the window, the mod list and the zip install are tested in anvil):
// every switch of app/*.cpp and every key of sacred.ini has a control, ini files of players keep working, the command
// line arrives as the engine reads it, the try list and the engine's mod rules. All files lie in the temp folder.
#ifndef _WIN32
#include <sys/stat.h>
#endif

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <regex>
#include <set>
#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "core/image.h"
#include "core/image_file.h"
#include "mods/mod_set.h"
#include "platform/os.h"
#include "re/launcher/command.h"
#include "re/launcher/system.h"
#include "sacred.h"

using namespace sacred;
using sacred::test::check;
namespace core = re::launcher;
namespace shell = sacred::launcher;

namespace {

#ifdef _WIN32
constexpr const char* kExe = ".exe";
#else
constexpr const char* kExe = "";
#endif

std::string repo_file(const std::string& name) {
    return core::join_path(SACRED_SOURCE_DIR, name);
}

std::string read_text(const std::string& path) {
    std::string out;
    core::read_file(path, &out);
    return out;
}

void write_text(const std::string& path, const std::string& text) {
    check(core::write_file(path, text), "written: " + path);
}

void remove_tree(const std::string& dir) {
    for (const std::string& name : core::list_dir(dir, kOnlyFolders)) remove_tree(core::join_path(dir, name));
    for (const std::string& name : core::list_dir(dir, kOnlyFiles)) re::remove_file(core::join_path(dir, name));
    re::remove_dir(dir);
}

std::string temp_dir(const char* name) {
    const std::string dir = core::join_path(temp_directory(), name);
    remove_tree(dir);
    core::make_dirs(dir);
    return dir;
}

std::string joined(const std::vector<std::string>& list) {
    std::string out;
    for (const std::string& s : list) out += " " + s;
    return out;
}

bool has(const std::vector<std::string>& list, const std::string& word) {
    return std::find(list.begin(), list.end(), word) != list.end();
}

std::string value_of(const std::vector<std::string>& args, const std::string& name) {
    const auto at = std::find(args.begin(), args.end(), name);
    return at == args.end() || at + 1 == args.end() ? std::string() : *(at + 1);
}

// The launcher without a window and without starting the engine.
struct Probe : shell::Launcher {
    using shell::Launcher::Launcher;
    std::vector<std::string> started;
    using shell::Launcher::arguments;

protected:
    core::RunResult run_engine(const core::Run& r) override {
        started = r.args;
        core::RunResult result;
        result.started = true;
        result.exit_code = 0;
        return result;
    }
};

struct Rig {
    shell::View view{shell::theme()};
    Probe launcher{shell::info(), view};

    // attended: the ini files are read and written like with a person at the window.
    Rig(const std::string& dir, const std::vector<std::string>& args, bool attended = true) {
        const std::string before = core::env_value("SACRED_BACKGROUND");
        core::set_env("SACRED_BACKGROUND", attended ? "0" : "1");
        view.attach(launcher);
        launcher.start(dir, args);
        core::set_env("SACRED_BACKGROUND", before);
    }
};

// Switches the source reads: arg_value("-x"), arg_flag("-x") and a == "-x" (app/options.cpp).
std::set<std::string> switches_in(const std::string& source) {
    static const std::regex pattern("(?:arg_value\\(|arg_flag\\(|\\ba ==)\\s*\"(-[A-Za-z0-9_-]+)\"");
    std::set<std::string> out;
    for (std::sregex_iterator it(source.begin(), source.end(), pattern), end; it != end; ++it)
        out.insert((*it)[1].str());
    return out;
}

// Switches that a control covers in another form: the launcher writes the setting (-res and -skipintro would overrule
// the original mode) or passes the folder itself.
const std::pair<const char*, const char*> kAlias[] = {
    {"-data", "game_dir"},        {"-mods", "mods_dir"},           {"-res", "resolution"},
    {"-fullscreen", "window"},    {"-exclusive", "window"},        {"-vsync", "vsync"},
    {"-renderer", "renderer"},    {"-original", "original_mode"},  {"-skipintro", "skip_intro"},
    {"-master", "master_server"}, {"-name", "player_name"},        {"-port", "net_port"},
    {"-menukey", "menu_key"},     {"-loot-filter", "loot_filter"}, {"-matchreport", "match_report"},
};
// Without a control, all reachable through "More switches": the preview views, another ini file for test runs and the
// language of the in-game menu for pictures.
const char* const kNoControl[] = {"-preview", "-ini", "-menulang"};

// A mod folder with something of every kind the engine compares.
void write_mod(const std::string& mods, const std::string& folder, const std::string& name, const std::string& extra,
               const std::string& value) {
    const std::string dir = core::join_path(mods, folder);
    write_text(core::join_path(dir, "mod.ini"), "[mod]\nname = " + name + "\nversion = 1.0\n" + extra);
    const std::vector<uint8_t> tga = encode_tga(Image(2, 2, 0xff112233u));
    write_text(core::join_path(dir, "textures/UI_MAIN_SKY.tga"), std::string(tga.begin(), tga.end()));
    write_text(core::join_path(dir, "tables/Weapon.csv"), "id,price\n7901," + value + "\n");
    write_text(core::join_path(dir, "text/us.txt"), "UI_OK=" + value + "\n");
    write_text(core::join_path(dir, "netscript/bin/NetScript/f.nsa"),
               "funktion \"Launcher_Test\"\n  IncVar 01:\"LauncherZaehler\" 0B:1\nende\n");
}

bool wins(const std::vector<core::ModConflict>& list, const std::string& what, const std::string& winner) {
    for (const core::ModConflict& c : list)
        if (c.what.find(what) != std::string::npos && c.winner == winner) return true;
    return false;
}

}  // namespace

SACRED_TEST(launcher_switches) {
    const std::string dir = temp_dir("sacred_launcher_switches");
    Rig rig(dir, {}, false);
    std::set<std::string> found;
    std::vector<std::string> elsewhere;
    const std::regex indirect("arg_(value|flag)\\((?!\")|__argv|GetCommandLine");
    for (const std::string& name : core::list_dir(repo_file("app"), kOnlyFiles)) {
        if (name.size() < 4 || name.compare(name.size() - 4, 4, ".cpp") != 0 || name.compare(0, 8, "preview_") == 0)
            continue;
        const std::string source = read_text(repo_file("app/" + name));
        for (const std::string& s : switches_in(source)) found.insert(s);
        if (name != "options.cpp" && std::regex_search(source, indirect)) elsewhere.push_back(name);
    }
    check(found.size() >= 30, "switches found in app/*.cpp: " + std::to_string(found.size()));
    check(elsewhere.empty(), "no switch is read past the pattern:" + joined(elsewhere));

    std::vector<std::string> names;
    for (const std::string& s : found) {
        bool other = false;
        for (const auto& a : kAlias) other = other || s == a.first;
        for (const char* n : kNoControl) other = other || s == n;
        if (!other) names.push_back(s);
    }
    const std::vector<std::string> missing = rig.launcher.model.uncovered_switches(names);
    check(missing.empty(), "every engine switch has a control, without:" + joined(missing));
    check(!rig.launcher.model.uncovered_switches({"-not-there"}).empty(), "the check notices a new switch");

    std::vector<std::string> stale;
    for (const core::Control& c : rig.launcher.model.controls())
        if (c.has_arg && !c.arg.name.empty() && !found.count(c.arg.name)) stale.push_back(c.arg.name);
    for (const auto& a : kAlias)
        if (!found.count(a.first) || !rig.launcher.model.find(a.second)) stale.push_back(a.first);
    check(stale.empty(), "no control or alias for a switch the engine does not know:" + joined(stale));
    remove_tree(dir);
}

SACRED_TEST(launcher_ini_keys) {
    const std::string dir = temp_dir("sacred_launcher_keys");
    Rig rig(dir, {}, false);
    // Keys: what format_settings writes, and what settings.cpp reads.
    std::set<std::string> keys;
    for (const auto& line : settings_values(UiSettings{})) keys.insert(line.first);
    const std::string source = read_text(repo_file("engine/ui/settings.cpp"));
    const std::regex read("key == \"([a-z_0-9]+)\"|\\{\"([a-z_0-9]+)\",\\s*&GameOptions");
    for (std::sregex_iterator it(source.begin(), source.end(), read), end; it != end; ++it)
        keys.insert((*it)[1].matched ? (*it)[1].str() : (*it)[2].str());
    check(keys.size() >= 70, "keys of sacred.ini found: " + std::to_string(keys.size()));
    std::vector<std::pair<std::string, std::string>> wanted;
    wanted.reserve(keys.size());
    for (const std::string& k : keys) wanted.emplace_back("", k);
    const std::vector<std::string> missing = rig.launcher.model.uncovered_keys("game", wanted);
    check(missing.empty(), "every key of sacred.ini has a control, without:" + joined(missing));

    std::vector<std::string> wrong;
    for (const core::Control& c : rig.launcher.model.controls()) {
        if (c.ini.empty() || c.ini[0].ini != "game") continue;
        const std::string& key = c.ini[0].key;
        const auto takes = [&key](const std::string& v) {
            return shell::ini_value(parse_settings(key + " = " + v + "\n"), key) == v;
        };
        if (!keys.count(key) || c.initial != shell::ini_value(UiSettings{}, key)) wrong.push_back(key);
        // Values and limits of the control are the engine's. A refused value leaves the default, so never ask for that.
        if (c.kind == core::Kind::Check && !(takes("0") && takes("1"))) wrong.push_back(key);
        if (c.kind == core::Kind::Choice && !c.editable)
            for (const core::Choice& choice : c.choices)
                if (!takes(choice.value)) wrong.push_back(key + "=" + choice.value);
        if (c.kind == core::Kind::Number || c.kind == core::Kind::Slider) {
            const long lo = long(c.min), hi = long(c.max);
            if (!takes(std::to_string(lo)) || !takes(std::to_string(hi)) || takes(std::to_string(hi + 1)) ||
                (lo > 0 && takes(std::to_string(lo - 1))))
                wrong.push_back(key);
        }
        if (c.kind == core::Kind::Keys)
            for (const std::string& name : c.key_names)
                if (!takes(name)) wrong.push_back(key + "=" + name);
    }
    check(wrong.empty(), "defaults, values and limits as the engine reads them:" + joined(wrong));
    check(core::ui::theme_problems(shell::theme()).empty(), "colours are readable");
    {
        const auto t = shell::theme();
        check(!t.title.empty() && !t.lettering.empty() && !t.spine.empty() && !t.icon.empty(),
              "title, lettering, spine and icon are in the program");
    }
    remove_tree(dir);
}

// Files written by hand, by the engine and by the launcher before this one.
SACRED_TEST(launcher_ini_roundtrip) {
    const std::string dir = temp_dir("sacred_launcher_roundtrip");
    const std::string ini = core::join_path(dir, "sacred.ini"), own = core::join_path(dir, "launcher.ini");
    const std::string hand =
        "# mine\nresolution = 2560x1080\n[video]\nvsync = 0\nmusic_volume = 40\nmusic_volume = 33\n"
        "net_port = nonsense\nfuture_key = 7\nui_scale = 1.25\n";
    write_text(ini, hand);
    write_text(own,
               "# re-sacredgold launcher settings\ngame_dir = \nclose_on_play = 0\nmods_dir = \nargs = -preview menu\n"
               "switch.class = 3\nswitch.tp = 3000,2900\nswitch.uw = 1\nswitch.script = C:\\x\\run.txt\n");
    {
        Rig rig(dir, {"-data", game_dir});
        core::Model& m = rig.launcher.model;
        check(m.value("resolution") == "2560x1080" && m.value("vsync") == "0" && m.value("ui_scale") == "1.25",
              "values of the file, also below a [section]");
        check(m.value("music_volume") == "33", "the last line of a key wins, as in the engine");
        check(m.value("net_port") == "26180", "a value the engine refuses shows the default");
        check(m.value("close_on_play") == "0" && m.value("class") == "3" && m.value("uw") == "1" &&
                  m.value("args") == "-preview menu" && m.value("script") == "C:\\x\\run.txt",
              "launcher.ini of the old launcher is taken over");
        check(rig.launcher.save() && read_text(ini) == hand, "saving without a change leaves sacred.ini as it is");

        m.set("vsync", "1");
        m.set("music_volume", "70");
        m.set("resolution", "1920 x 1080");
        m.set("key_map", "");
        m.set("quick_cast", "1");
        check(rig.launcher.save(), "saved");
        UiSettings after;
        load_settings(ini, &after);
        check(after.vsync && after.music_volume == 70 && after.width == 1920 && after.quick_cast &&
                  after.keys.vk[size_t(KeyAction::Map)][0] == 0,
              "the engine reads the new values, a cleared key stays free");
        const std::string text = read_text(ini);
        check(text.find("# mine\n") == 0 && text.find("future_key = 7\n") != std::string::npos &&
                  text.find("resolution = 1920x1080\n") != std::string::npos,
              "comments and unknown keys stay");
    }
    Rig again(dir, {"-data", game_dir});
    check(again.launcher.model.value("music_volume") == "70" && again.launcher.model.value("key_map") == "none" &&
              again.launcher.model.value("class") == "3",
          "a second start reads what was saved");
    remove_tree(dir);
}

// The launcher inside a macOS app writes where the engine of the app reads, never into the bundle.
SACRED_TEST(launcher_app_bundle) {
    const std::string dir = temp_dir("sacred_launcher_bundle");
    const std::string bundle = core::join_path(dir, "Sacred Gold.app/Contents/MacOS");
    core::make_dirs(bundle);
    core::make_dirs(core::join_path(dir, "PAK"));
    write_text(core::join_path(dir, "PAK/texture.pak"), "game data beside the app");
    Rig rig(bundle, {});
    core::Model& m = rig.launcher.model;
    m.set("skip_intro", m.value("skip_intro") == "1" ? "0" : "1");
    check(rig.launcher.save(), "saved");
    check(file_exists(core::join_path(dir, "sacred.ini")) && !file_exists(core::join_path(bundle, "sacred.ini")),
          "sacred.ini lies beside the app, not in it");
    check(core::list_dir(bundle, kOnlyFiles).empty() && core::list_dir(bundle, kOnlyFolders).empty(),
          "nothing was written into the bundle");
    remove_tree(dir);
}

SACRED_TEST_DATA(launcher_command_line) {
    const std::string dir = temp_dir("sacred_launcher_args");
    write_text(core::join_path(dir, std::string("re-sacredgold") + kExe), "x");
    Rig rig(dir, {"-data", game_dir});
    core::Model& m = rig.launcher.model;
    std::vector<std::string> args = rig.launcher.arguments();
    check(args == std::vector<std::string>({"-data", game_dir, "-mods", core::join_path(dir, "mods")}),
          "nothing set: only the folders:" + joined(args));

    check(m.find("class")->choices.size() == 9 && m.find("class")->choices.back().value == "9" &&
              m.find("autopilot-class")->choices.size() == 8 &&
              m.find("autopilot-class")->choices.front().value.empty(),
          "the hero lists: main menu or Seraphim first, then every class");

    for (const auto& pair : std::vector<std::pair<std::string, std::string>>{{"class", "2"},
                                                                             {"tp", "3000, 2900"},
                                                                             {"zoom", "1.5"},
                                                                             {"no-logos", "1"},
                                                                             {"cheat-god", "1"},
                                                                             {"script", "C:\\Test Ordner\\run.txt"},
                                                                             {"session", "Round \\"},
                                                                             {"args", "-sector 1,2"},
                                                                             {"showcase-speed", "2.9"},
                                                                             {"background", "1"}})
        m.set(pair.first, pair.second);
    args = core::split_command_line(core::join_command_line(rig.launcher.arguments()));
    check(value_of(args, "-class") == "2" && value_of(args, "-tp") == "3000,2900" && value_of(args, "-zoom") == "1.5" &&
              has(args, "-no-logos") && has(args, "-cheat-god") &&
              value_of(args, "-script") == "@C:\\Test Ordner\\run.txt" && value_of(args, "-session") == "Round \\" &&
              value_of(args, "-sector") == "1,2" && value_of(args, "-showcase-speed") == "2.9",
          "switches arrive as typed:" + joined(args));
    check(std::count(args.begin(), args.end(), "-showcase-speed") == 1, "the speed is passed once");
    check(!has(args, "-background"), "no background run without an end");
    m.set("quit", "30");
    check(has(rig.launcher.arguments(), "-background"), "with \"Quit after\" the background run is passed");

    m.set("original_mode", "1");
    args = rig.launcher.arguments();
    check(!has(args, "-zoom") && !has(args, "-no-logos") && !has(args, "-cheat-god") && value_of(args, "-class") == "2",
          "original mode drops what would change the original:" + joined(args));

    for (const char* bad : {"tp=1", "tp=a,b", "resolution=100x100", "resolution=abc", "showcase-speed=fast",
                            "session=a\"b", "player_name=a#b", "master_server=a b", "loot_hide_types=nothing"}) {
        const std::string pair = bad;
        const size_t eq = pair.find('=');
        const std::string before = m.value(pair.substr(0, eq));
        m.set(pair.substr(0, eq), pair.substr(eq + 1));
        check(!rig.launcher.problems(false).empty(), "refused: " + pair);
        m.set(pair.substr(0, eq), before);
    }

    m.set("original_mode", "0");
    check(rig.launcher.play() && has(rig.launcher.started, "-class"), "Play starts the engine with the switches");
    Rig later(dir, {"-data", game_dir});
    check(later.launcher.model.value("class") == "2" && later.launcher.model.value("quit").empty() &&
              later.launcher.model.value("background") != "1",
          "switches are remembered, one time switches are not");
    remove_tree(dir);
}

SACRED_TEST_DATA(launcher_try_list) {
    const std::vector<shell::TryPlace> list = shell::parse_try_list(read_text(repo_file("tools/try.txt")));
    check(list.size() >= 5, "places in tools/try.txt: " + std::to_string(list.size()));
    const std::string dir = temp_dir("sacred_launcher_try");
    write_text(core::join_path(dir, std::string("re-sacredgold") + kExe), "x");
    write_text(core::join_path(dir, "try.txt"), "# x\n a | Text |-tp 1,2| key i; key l \nbroken\na|Other|-class 3|\n");
    Rig rig(dir, {"-data", game_dir});
    std::set<std::string> known;
    for (const core::Control& c : rig.launcher.model.controls())
        if (c.has_arg) known.insert(c.arg.name);
    for (const auto& a : kAlias) known.insert(a.first);
    for (const shell::TryPlace& p : list)
        for (const std::string& a : core::split_command_line(p.args))
            if (a.size() > 1 && a[0] == '-' && !std::isdigit(static_cast<unsigned char>(a[1])))
                check(known.count(a) > 0, p.name + ": unknown switch " + a);

    core::Model& m = rig.launcher.model;
    check(m.find("try") && m.find("try")->choices.size() == 2 && m.value("try_text") == "Text",
          "two places, the broken line is skipped");
    m.set("cheat-kill", "1");
    m.set("mute", "1");
    core::Progress quiet;
    rig.launcher.press("try_it", quiet);
    const std::vector<std::string>& args = rig.launcher.started;
    check(value_of(args, "-class") == "1" && value_of(args, "-tp") == "1,2" && has(args, "-script-input") &&
              value_of(args, "-script").find("; key i; key l") != std::string::npos && has(args, "-cheat-kill") &&
              !has(args, "-mute"),
          "Try it: the place, the ticked cheats and nothing else:" + joined(args));
    rig.launcher.set("try", "1");
    check(m.value("try_text") == "Other", "the text follows the chosen place");
    rig.launcher.press("try_it", quiet);
    check(value_of(rig.launcher.started, "-class") == "3" &&
              std::count(rig.launcher.started.begin(), rig.launcher.started.end(), "-class") == 1,
          "a place with its own class");
    remove_tree(dir);
}

// Who wins between two mods is decided by the engine's rules, not by file names alone.
SACRED_TEST(launcher_mod_rules) {
    const std::string dir = temp_dir("sacred_launcher_mods");
    const std::string mods = core::join_path(dir, "mods");
    write_mod(mods, "one", "Mod One", "", "100");
    write_mod(mods, "два", "Mod Two", "", "200");
    write_mod(mods, "future", "Mod Future", "min_engine = 99.0\n", "300");
    write_mod(mods, "needy", "Mod Needy", "requires = missing_mod\n", "400");
    write_text(core::join_path(mods, "load_order.txt"), "one\nдва\nfuture\nneedy\n");
    Rig rig(dir, {"-data", game_dir});
    std::vector<core::ModConflict> c = rig.launcher.conflicts();
    check(wins(c, "textures/UI_MAIN_SKY", "Mod One") && wins(c, "tables/weapon 7901.price", "Mod One") &&
              wins(c, "text/us: UI_OK", "Mod One") && wins(c, "netscript bin/netscript: Launcher_Test", "Mod One"),
          "texture, table cell, text and script function: the upper mod wins");
    check(!wins(c, "textures", "Mod Future"), "a mod that needs a newer engine does not take part");
    check(std::any_of(c.begin(), c.end(),
                      [](const core::ModConflict& k) {
                          return k.loser.empty() && k.what.find("requires missing_mod") != std::string::npos;
                      }),
          "a missing requirement is named");
    rig.launcher.mods.move(1, -1);
    c = rig.launcher.conflicts();
    check(wins(c, "textures/UI_MAIN_SKY", "Mod Two") && wins(c, "netscript", "Mod Two"), "swapped: Mod Two wins");
    remove_tree(dir);
}

// The built program itself, unattended: it reads and writes the files and writes the engine's command line.
SACRED_TEST(launcher_program) {
    const std::string program = std::string("re-sacredgold-launcher") + kExe;
    const std::string built = core::join_path(core::executable_dir(), program);
    check(core::file_exists(built), "the launcher lies beside sacred_test (CMAKE_RUNTIME_OUTPUT_DIRECTORY)");
    if (!core::file_exists(built)) return;
    const std::string dir = temp_dir("sacred_launcher Программа");
    const std::string exe = core::join_path(dir, program), ini = core::join_path(dir, "other.ini"),
                      dump = core::join_path(dir, "args.txt"), shot = core::join_path(dir, "shot.png");
    check(re::copy_file(built, exe, kReplaceExisting), "copied into a folder of its own");
#ifndef _WIN32
    check(::chmod(exe.c_str(), 0755) == 0, "executable");  // re::copy_file writes a plain file
#endif
    write_text(ini, "music_volume = 12\n");
    core::Run run;
    run.exe = exe;
    run.args = {"-background", "-data", game_dir, "-ini",  ini,  "-set",  "vsync=0", "-set",
                "class=4",     "-tab",  "mods",   "-shot", shot, "-save", "-dump",   dump};
    run.args.insert(run.args.end(), {"-set", "original-saves=" + dir});
    run.dir = dir;
    run.wait = true;
    run.timeout_ms = 5 * 60 * 1000;  // generous: tools/check.py runs below normal priority
    const core::RunResult result = core::run(run);
    check(result.started && !result.timed_out && result.exit_code == 0,
          "the launcher ends with 0: " + std::to_string(result.exit_code) + " " + result.error);
    const std::string args = read_text(dump), text = read_text(ini);
    check(args.find("-class 4") != std::string::npos && args.find("-data ") == 0, "command line: " + args);
    check(args.find("-original-saves") != std::string::npos && args.find("Программа") != std::string::npos,
          "a folder outside the code page reaches the command line");
    check(text.find("music_volume = 12") != std::string::npos && text.find("vsync = 0") != std::string::npos,
          "the named ini is read and written: " + text);
    check(!core::file_exists(core::join_path(dir, "sacred.ini")) &&
              !core::file_exists(core::join_path(dir, "launcher.ini")),
          "an unattended run leaves the player's files alone");
    check(core::file_size(shot) > 1000, "-shot writes the picture of the window");
    remove_tree(dir);
}
