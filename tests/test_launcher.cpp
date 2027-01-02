// The launcher of this game (launcher/sacred.h; the window, the mod list and the zip install are tested in anvil):
// every switch of app/*.cpp and every key of sacred.ini has a control or exception, ini files keep working, the command
// line arrives as the engine reads it, and the engine's mod rules. All files lie in the temp folder.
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
#include "re/launcher/standard.h"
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
    {"-data", "game_dir"},        {"-mods", "mods_dir"},           {"-res", "window_size"},
    {"-fullscreen", "window"},    {"-exclusive", "window"},        {"-vsync", "vsync"},
    {"-renderer", "renderer"},    {"-original", "original_mode"},  {"-skipintro", "skip_intro"},
    {"-master", "master_server"}, {"-name", "player_name"},        {"-port", "net_port"},
    {"-menukey", "menu_key"},     {"-loot-filter", "loot_filter"}, {"-matchreport", "match_report"},
};
// Developer switches remain available through anvil's -set pass-through, not as player-facing controls.
const char* const kNoControl[] = {
    "-preview",
    "-ini",
    "-menulang",
    "-class",
    "-uw",
    "-load",
    "-tp",
    "-daytime",
    "-weather",
    "-host",
    "-join",
    "-session",
    "-max-players",
    "-difficulty",
    "-bind",
    "-cheat-kill",
    "-cheat-god",
    "-cheat-arts",
    "-cheat-menu",
    "-cheat-speed",
    "-wear",
    "-gold",
    "-autosave-minutes",
    "-mute",
    "-turbo",
    "-zoom",
    "-no-logos",
    "-no-intro",
    "-look",
    "-slots",
    "-original-saves",
    "-script",
    "-script-input",
    "-realtime",
    "-shot",
    "-shot-at",
    "-quit",
    "-background",
    "-autopilot",
    "-autopilot-seed",
    "-autopilot-class",
    "-autopilot-from",
    "-routes",
    "-autopilot-out",
    "-showcase",
    "-showcase-window",
    "-showcase-speed",
    "-showcase-sound",
    "-showcase-hold",
    "-showcase-nomusic",
    "-showcase-record",
};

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

struct SwitchAudit {
    std::set<std::string> found;
    std::vector<std::string> elsewhere;
};

static SwitchAudit audit_app_switches() {
    SwitchAudit audit;
    const std::regex indirect("arg_(value|flag)\\((?!\\\")|__argv|GetCommandLine");
    for (const std::string& name : core::list_dir(repo_file("app"), kOnlyFiles)) {
        if (name.size() < 4 || name.compare(name.size() - 4, 4, ".cpp") != 0 || name.compare(0, 8, "preview_") == 0)
            continue;
        const std::string source = read_text(repo_file("app/" + name));
        for (const std::string& s : switches_in(source)) audit.found.insert(s);
        if (name != "options.cpp" && std::regex_search(source, indirect)) audit.elsewhere.push_back(name);
    }
    return audit;
}

static bool switch_exception(const std::string& name) {
    for (const auto& alias : kAlias)
        if (name == alias.first) return true;
    for (const char* excepted : kNoControl)
        if (name == excepted) return true;
    return false;
}

static std::vector<std::string> stale_launcher_switches(const core::Model& model, const std::set<std::string>& found) {
    std::vector<std::string> stale;
    for (const core::Control& control : model.controls())
        if (control.has_arg && !control.arg.name.empty() && !found.count(control.arg.name))
            stale.push_back(control.arg.name);
    for (const auto& alias : kAlias)
        if (!found.count(alias.first) || !model.find(alias.second)) stale.push_back(alias.first);
    return stale;
}

SACRED_TEST(launcher_switches) {
    const std::string dir = temp_dir("sacred_launcher_switches");
    Rig rig(dir, {}, false);
    const SwitchAudit audit = audit_app_switches();
    check(audit.found.size() >= 30, "switches found in app/*.cpp: " + std::to_string(audit.found.size()));
    check(audit.elsewhere.empty(), "no switch is read past the pattern:" + joined(audit.elsewhere));
    std::vector<std::string> names;
    for (const std::string& name : audit.found)
        if (!switch_exception(name)) names.push_back(name);
    const std::vector<std::string> missing = rig.launcher.model.uncovered_switches(names);
    check(missing.empty(), "every engine switch has a control, without:" + joined(missing));
    check(!rig.launcher.model.uncovered_switches({"-not-there"}).empty(), "the check notices a new switch");
    check(re::launcher::standard_problems(rig.launcher.model).empty(), "standard launcher pages");
    // Effects and voice mirror the original F10 sliders, whose documented scale is 0 to 125.
    check(re::launcher::setting_problems(rig.launcher.model, {"sfx_volume", "voice_volume"}).empty(),
          "shared launcher settings use the anvil keys and values");
    const std::vector<std::string> stale = stale_launcher_switches(rig.launcher.model, audit.found);
    check(stale.empty(), "no control or alias for a switch the engine does not know:" + joined(stale));
    remove_tree(dir);
}

static bool setting_accepts(const std::string& key, const std::string& value) {
    return shell::ini_value(parse_settings(key + " = " + value + "\n"), key) == value;
}

static bool choice_values_match(const core::Control& control, const std::string& key) {
    for (const core::Choice& choice : control.choices)
        if (!setting_accepts(key, choice.value)) return false;
    return true;
}

static bool numeric_limits_match(const core::Control& control, const std::string& key) {
    const long low = long(control.min), high = long(control.max);
    return setting_accepts(key, std::to_string(low)) && setting_accepts(key, std::to_string(high)) &&
           !setting_accepts(key, std::to_string(high + 1)) &&
           (low == 0 || !setting_accepts(key, std::to_string(low - 1)));
}

static bool key_values_match(const core::Control& control, const std::string& key) {
    for (const std::string& name : control.key_names)
        if (!setting_accepts(key, name)) return false;
    return true;
}

static bool values_match(const core::Control& control, const std::string& key) {
    if (control.kind == core::Kind::Check) return setting_accepts(key, "0") && setting_accepts(key, "1");
    if (control.kind == core::Kind::Choice && !control.editable) return choice_values_match(control, key);
    if (control.kind == core::Kind::Number || control.kind == core::Kind::Slider)
        return numeric_limits_match(control, key);
    if (control.kind == core::Kind::Keys) return key_values_match(control, key);
    return true;
}

static bool control_matches_settings(const core::Control& control, const std::set<std::string>& keys) {
    if (control.ini.empty() || control.ini[0].ini != "game") return true;
    const std::string& key = control.ini[0].key;
    if (control.id == "window_size")
        return keys.count("width") && keys.count("height") && control.ini.size() == 2 &&
               control.ini[1].key == "height" && control.initial == "1280x720";
    return keys.count(key) && control.initial == shell::ini_value(UiSettings{}, key) && values_match(control, key);
}

static bool reads_existing_settings(const core::Model& model) {
    return model.value("window_size") == "2560x1080" && model.value("vsync") == "0" &&
           model.value("ui_scale") == "1.25" && model.value("music_volume") == "33" &&
           model.value("net_port") == "26180";
}

static bool ignores_old_developer_values(const core::Model& model) {
    return model.value("close_on_play") == "0" && !model.find("class") && !model.find("uw") && !model.find("script") &&
           !model.find("args");
}

static bool saved_engine_values_match(const UiSettings& settings) {
    return settings.vsync && settings.music_volume == 70 && settings.width == 1920 && settings.quick_cast &&
           settings.cheats && settings.keys.vk[size_t(KeyAction::Map)][0] == 0;
}

static bool preserved_file_content(const std::string& text) {
    return text.find("# mine\n") == 0 && text.find("future_key = 7\n") != std::string::npos &&
           text.find("width = 1920\n") != std::string::npos && text.find("height = 1080\n") != std::string::npos &&
           text.find("resolution =") == std::string::npos;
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
    keys.erase("resolution");  // old joined key, covered by window_size.formerly_joined
    check(keys.size() >= 70, "keys of sacred.ini found: " + std::to_string(keys.size()));
    std::vector<std::pair<std::string, std::string>> wanted;
    wanted.reserve(keys.size());
    for (const std::string& k : keys) wanted.emplace_back("", k);
    const std::vector<std::string> missing = rig.launcher.model.uncovered_keys("game", wanted);
    check(missing.empty(), "every key of sacred.ini has a control, without:" + joined(missing));

    std::vector<std::string> wrong;
    for (const core::Control& control : rig.launcher.model.controls())
        if (!control_matches_settings(control, keys) && !control.ini.empty()) wrong.push_back(control.ini[0].key);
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
        check(reads_existing_settings(m), "values of the file, also below a [section]");
        check(ignores_old_developer_values(m), "developer switches from an older launcher are ignored");
        check(rig.launcher.save() && read_text(ini).find("resolution =") == std::string::npos &&
                  read_text(ini).find("width = 2560\n") != std::string::npos &&
                  read_text(ini).find("height = 1080\n") != std::string::npos,
              "saving an old joined size migrates it to width and height");

        m.set("vsync", "1");
        m.set("music_volume", "70");
        m.set("window_size", "1920 x 1080");
        m.set("key_map", "");
        m.set("quick_cast", "1");
        m.set("cheats", "1");
        check(rig.launcher.save(), "saved");
        UiSettings after;
        load_settings(ini, &after);
        check(saved_engine_values_match(after), "the engine reads the new values, a cleared key stays free");
        const std::string text = read_text(ini);
        check(preserved_file_content(text), "comments and unknown keys stay");
    }
    Rig again(dir, {"-data", game_dir});
    check(again.launcher.model.value("music_volume") == "70" && again.launcher.model.value("key_map") == "none" &&
              again.launcher.model.value("cheats") == "1" && !again.launcher.model.find("class"),
          "a second start reads saved settings and ignores removed controls");
    remove_tree(dir);
}

// The layout of the original moves the key rows at once, a key the player has chosen stays.
SACRED_TEST(launcher_key_layout) {
    const std::string dir = temp_dir("sacred_launcher_keys");
    const std::string ini = core::join_path(dir, "sacred.ini");
    write_text(ini, "key_horse = J\nkey_collect = A\nkey_character = C\n");
    Rig rig(dir, {"-data", game_dir});
    const core::Model& m = rig.launcher.model;
    check(m.value("key_horse") == "J" && m.value("key_help") == "none", "our layout first");
    check(rig.launcher.set("key_layout", "original"), "the layout of the original");
    check(m.value("key_help") == "H" && m.value("key_combos") == "C" && m.value("key_character") == "none" &&
              m.value("key_horse") == "J",
          "the rows move, the chosen key stays");
    check(rig.launcher.save(), "saved");
    UiSettings after;
    load_settings(ini, &after);
    KeyBinds expected(KeyLayout::Original);
    expected.vk[size_t(KeyAction::Horse)][0] = 'J';
    check(after.key_layout == KeyLayout::Original && after.keys == expected, "the engine reads the same keys");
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

    for (const auto& pair : std::vector<std::pair<std::string, std::string>>{
             {"window_size", "1920x1080"}, {"cheats", "1"}, {"net_port", "26000"}, {"mods_dir", "mods-test"}})
        m.set(pair.first, pair.second);
    args = core::split_command_line(core::join_command_line(rig.launcher.arguments()));
    check(!has(args, "-res") && !has(args, "-port") && has(args, "-mods"),
          "player settings stay in sacred.ini:" + joined(args));
    check(m.value("cheats") == "1", "the Cheats control stores the shared setting");

    m.set("original_mode", "1");
    args = rig.launcher.arguments();
    check(!has(args, "-res") && !has(args, "-port"),
          "original mode drops settings that change the original:" + joined(args));

    for (const char* bad : {"window_size=100x100", "window_size=abc", "player_name=a#b", "master_server=a b",
                            "loot_hide_types=nothing"}) {
        const std::string pair = bad;
        const size_t eq = pair.find('=');
        const std::string before = m.value(pair.substr(0, eq));
        m.set(pair.substr(0, eq), pair.substr(eq + 1));
        check(!rig.launcher.problems(false).empty(), "refused: " + pair);
        m.set(pair.substr(0, eq), before);
    }

    m.set("original_mode", "0");
    check(rig.launcher.play() && !has(rig.launcher.started, "-res"), "Play starts the engine with sacred.ini settings");
    Rig later(dir, {"-data", game_dir});
    check(later.launcher.model.value("window_size") == "1920x1080" && later.launcher.model.value("cheats") == "1",
          "settings are remembered");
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
                "-class=4",    "-tab",  "mods",   "-shot", shot, "-save", "-dump",   dump};
    run.args.insert(run.args.end(), {"-set", "-original-saves=" + dir});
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
