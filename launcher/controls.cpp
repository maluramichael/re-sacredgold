// The controls of the launcher: which setting of sacred.ini and which start switch of sacred.exe sits where.
// Two ways, kept apart: a setting is stored in sacred.ini (the engine reads it itself), a developer switch is kept in
// launcher.ini and appended to the command line; an empty one adds nothing. tests/test_launcher.cpp reads the switches
// from app/*.cpp and the keys from ui/settings and fails when one has no control.
#ifdef _WIN32
#include <windows.h>
#else
#include <SDL.h>
#endif

#include <algorithm>
#include <cstdlib>
#include <set>
#include <utility>

#include "mods/mod_set.h"
#include "re/launcher/performance.h"
#include "re/launcher/system.h"
#include "sacred.h"
#include "ui/key_names.h"

namespace sacred::launcher {
namespace {

using re::launcher::Choice;
using re::launcher::Control;
using re::launcher::Form;
using re::launcher::Kind;
using re::launcher::Model;
using re::launcher::PathKind;

struct Builder {
    Model& model;
    const UiSettings defaults{};
    std::string page, group;

    Control& add(Kind kind, const std::string& id, const std::string& label) {
        return model.add(page, kind, id, label).in_group(group);
    }
    // A key of sacred.ini, the id is the key. The default is what the engine writes without one.
    Control& ini(Kind kind, const std::string& key, const std::string& label) {
        return add(kind, key, label).stored("game", "", key).with_default(ini_value(defaults, key));
    }
    // A start switch for the next start only; the id is the name without the dash.
    Control& once(Kind kind, const std::string& name, const std::string& label) {
        Control& c = add(kind, name.substr(1), label);
        return kind == Kind::Check ? c.as_flag({name}) : c.as_switch(name);
    }
    // A start switch the launcher remembers in launcher.ini as switch.<name>.
    Control& sw(Kind kind, const std::string& name, const std::string& label) {
        return once(kind, name, label).stored("own", "", "switch." + name.substr(1));
    }
};

// The engine takes its command line in the code page of the system.
std::string passable(const Model&, const std::string& value) {
    std::string ansi;
    if (value.find('"') != std::string::npos) return "Quotation marks are not allowed.";
    return re::launcher::to_ansi(value, &ansi) ? "" : "This text has characters that cannot be passed to the game.";
}

std::string not_in_original(const Model& m) {
    return m.checked("original_mode") ? "Not in original mode." : "";
}

// The engine keeps a value it does not accept as it was: accepted is only what it writes back unchanged.
std::function<std::string(const Model&, const std::string&)> accepted(const std::string& key, const std::string& why) {
    return [key, why](const Model&, const std::string& value) {
        const UiSettings next = parse_settings(key + " = " + value + "\n");
        return ini_value(next, key) == value ? std::string() : why;
    };
}

// The modes of the first screen, without a screen none (the field stays free to type).
std::set<std::pair<int, int>> screen_modes() {
    std::set<std::pair<int, int>> sizes;
#ifdef _WIN32
    DEVMODEW mode = {};
    mode.dmSize = sizeof(mode);
    for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &mode); ++i)
        sizes.insert({int(mode.dmPelsWidth), int(mode.dmPelsHeight)});
#else
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) return sizes;
    SDL_DisplayMode mode = {};
    for (int i = 0; i < SDL_GetNumDisplayModes(0); ++i)
        if (SDL_GetDisplayMode(0, i, &mode) == 0) sizes.insert({mode.w, mode.h});
    SDL_QuitSubSystem(SDL_INIT_VIDEO);  // counted: the window of the launcher keeps its own
#endif
    return sizes;
}

std::vector<Choice> screen_sizes() {
    std::vector<Choice> out;
    for (const auto& s : screen_modes()) {
        if (s.first < 640 || s.second < 480) continue;
        const std::string text = std::to_string(s.first) + "x" + std::to_string(s.second);
        out.push_back({text, text});
    }
    return out;
}

// Every key the engine names among those allowed.
std::vector<Choice> keys_allowed(bool (*allowed)(int)) {
    std::vector<Choice> out;
    for (int vk = 1; vk < 255; ++vk)
        if (allowed(vk)) out.push_back({key_name(vk), key_name(vk)});
    return out;
}

const std::vector<Choice> hero_classes = {{"1", "Seraphim"}, {"2", "Gladiator"}, {"3", "Battle Mage"},
                                          {"4", "Dark Elf"}, {"5", "Wood Elf"},  {"6", "Vampiress"},
                                          {"8", "Dwarf"},    {"9", "Daemon"}};
std::vector<Choice> window_modes() {
    std::vector<Choice> out = {{"windowed", "Window"}, {"borderless", "Borderless full screen"}};
#ifdef _WIN32
    out.push_back({"exclusive", "Exclusive full screen"});
#endif
    return out;
}

std::vector<Choice> renderers() {
    std::vector<Choice> out = {{"auto", "Automatic"}};
#ifdef _WIN32
    out.push_back({"d3d9", "Direct3D 9"});
#elif defined(__APPLE__)
    out.push_back({"metal", "Metal"});
#endif
    out.push_back({"gdi", "GDI (software)"});
    return out;
}

constexpr const char* kNoEffect = "Saved like in the original, the engine does not act on it yet.";

void declare_frame(Builder& b) {
    b.page = "", b.group = "";
    b.add(Kind::Path, "game_dir", "Sacred Gold folder").stored("own", "", "game_dir");
    b.add(Kind::Check, "close_on_play", "Close the launcher when the game starts")
        .stored("own", "", "close_on_play")
        .with_default("1");
}

void declare_game(Builder& b) {
    b.page = "game", b.group = "Start";
    b.ini(Kind::Check, "original_mode", "Original mode (1024x768, as in the original)")
        .with_help("No extras of the engine, no mods, films as in the original.");
    b.ini(Kind::Check, "skip_intro", "Skip intro movies (logos and new-game intro)")
        .with_help("No effect in original mode.");
    b.ini(Kind::Check, "explore_map", "Record explored map");
    b.ini(Kind::Check, "violence", "Show violence").with_help(kNoEffect);

    b.group = "Extras of the engine";
    b.ini(Kind::Check, "achievements", "Achievements").with_help("Never in original mode.");
    b.ini(Kind::Check, "shared_chest", "Shared chest for all heroes (F10 menu)").with_help("Never in original mode.");
    b.ini(Kind::Check, "damage_meter", "Damage meter").with_help("Never in original mode.");
    b.ini(Kind::Check, "minimap", "Minimap").with_help("Never in original mode.");
    b.ini(Kind::Check, "compare_tooltip", "Item tooltips compare with the worn item")
        .with_help("Never in original mode.");

    b.group = "Saving";
    b.ini(Kind::Check, "autosave", "Quest save points (original Autosave)")
        .with_help("The quest scripts save at their save points, as in the original.");
    b.ini(Kind::Check, "modern_autosave", "Auto-save by the engine").with_help("Never in original mode.");
    b.ini(Kind::Number, "autosave_minutes", "Auto-save every (minutes)").with_range(1, 60).whole = true;
    b.ini(Kind::Number, "autosave_slots", "Auto-save slots").with_range(1, 10).whole = true;
    b.ini(Kind::Check, "autosave_wait_combat", "Auto-save waits for combat to end");
    b.ini(Kind::Check, "export_original_saves", "Also save in original format (save\\original)")
        .with_help("For a game loaded from a save of the original.");

    b.group = "Loot names on the ground";
    b.ini(Kind::Choice, "loot_filter", "Names of unwanted loot")
        .with_choices({{"off", "Shown"}, {"dim", "Dimmed"}, {"hide", "Hidden"}})
        .with_help("Picking up is not affected. Never in original mode.");
    b.ini(Kind::Choice, "loot_min_quality", "Wanted from quality")
        .with_choices(
            {{"normal", "Normal"}, {"magic", "Magic"}, {"rare", "Rare"}, {"unique", "Unique"}, {"set", "Set"}});
    b.ini(Kind::Text, "loot_hide_types", "Unwanted item types")
        .with_check([](const Model&, const std::string& v) {
            uint32_t mask = 0;
            return rules::parse_loot_classes(v, &mask) ? std::string() : "Use item types separated by commas, or none.";
        })
        .with_help(
            "none, or for example potion,rune: weapon, shield, armour, helmet, boots, belt, shoulder, arms, "
            "greaves, gloves, wings, ring, amulet, potion, book, rune, upgrade, other.");
    b.ini(Kind::Number, "loot_min_value", "Unwanted below this gold value")
        .with_range(0, kLootMaxValue)
        .with_help("0: no rule.")
        .whole = true;
    b.ini(Kind::Choice, "loot_key", "Key that shows all names").with_choices(keys_allowed(loot_key_allowed));
}

void declare_picture(Builder& b) {
    b.page = "picture", b.group = "Window";
    Control& size = b.ini(Kind::Choice, "resolution", "Resolution").with_choices(screen_sizes());
    size.editable = true;
    size.with_help("Window or exclusive screen mode, 320x240 to 16384x16384.")
        .with_check([](const Model&, const std::string& v) {
            int w = 0, h = 0;
            return re::launcher::parse_size(v, &w, &h) && w >= 320 && h >= 240 ? std::string()
                                                                               : "Use width x height, 320x240 or more.";
        });
    b.ini(Kind::Choice, "window", "Window mode").with_choices(window_modes());
    b.ini(Kind::Choice, "renderer", "Renderer").with_choices(renderers());
    b.ini(Kind::Check, "vsync", "Vertical sync");

    b.group = "Interface";
    b.ini(Kind::Choice, "ui_scale", "Interface size")
        .with_choices({{"auto", "Auto (fit)"},
                       {"1", "1x"},
                       {"1.5", "1.5x"},
                       {"2", "2x"},
                       {"2.5", "2.5x"},
                       {"3", "3x"},
                       {"4", "4x"}});
    b.ini(Kind::Check, "ui_integer", "Whole-number size only (sharp pixels)");
    re::launcher::add_performance_display(b.model, b.page, "game", "");
    b.ini(Kind::Slider, "map_alpha", "Map opacity").with_range(0, 254).whole = true;

    b.group = "Detail";
    b.ini(Kind::Choice, "detail_level", "Detail level")
        .with_choices({{"0", "Low"}, {"1", "Medium"}, {"2", "High"}})
        .with_help(kNoEffect);
    b.ini(Kind::Check, "fsaa", "Smooth edges (FSAA)").with_help(kNoEffect);
    b.ini(Kind::Check, "screen_quake", "Screen quake")
        .with_help("Heavy landings, explosions and the steps of big demons shake the picture.");
}

void declare_sound(Builder& b) {
    b.page = "sound", b.group = "Volume";
    b.ini(Kind::Slider, "music_volume", "Music").with_range(0, 100).whole = true;
    b.ini(Kind::Slider, "sfx_volume", "Effects").with_range(0, 125).whole = true;
    b.ini(Kind::Slider, "voice_volume", "Voices").with_range(0, 125).with_help(kNoEffect).whole = true;
    b.group = "Device";
    b.ini(Kind::Check, "sound", "Sound").with_help(kNoEffect);
    b.ini(Kind::Choice, "sound_quality", "Sound quality")
        .with_choices({{"0", "Low"}, {"1", "Medium"}, {"2", "High"}})
        .with_help(kNoEffect);
}

void declare_controls(Builder& b) {
    b.page = "controls", b.group = "Play";
    b.ini(Kind::Choice, "pickup_auto", "Pick up automatically")
        .with_choices({{"0", "Everything"}, {"1", "Gold and unique items"}, {"2", "Gold only"}})
        .with_help(kNoEffect);
    b.ini(Kind::Check, "pickup_anim", "Pick-up animation").with_help(kNoEffect);
    b.ini(Kind::Check, "auto_track", "Track the attacked enemy").with_help(kNoEffect);
    b.ini(Kind::Check, "waypoint_map", "Waystones: choose the destination on the world map")
        .with_help("Never in original mode.");
    b.ini(Kind::Check, "quick_cast", "Quick cast")
        .with_help("The key of a combat art slot casts at the pointer. Never in original mode.");
    b.ini(Kind::Choice, "menu_key", "Key of the in-game menu").with_choices(keys_allowed(menu_key_allowed));

    // Two keys per action; "none" is free. In original mode the keys of the original apply.
    std::vector<std::string> names{"none"};
    for (int vk = 1; vk < 255; ++vk)
        if (bind_key_allowed(vk)) names.push_back(key_name(vk));
    for (const int slot : {0, 1}) {
        b.group = slot == 0 ? "Keys" : "Second keys";
        for (const KeyActionInfo& action : kKeyActions) {
            const std::string label = slot == 0 ? action.en : std::string(action.en) + " (2nd)";
            Control& c = b.ini(Kind::Keys, slot == 0 ? action.id : action.id2, label);
            c.max_keys = 1;
            c.key_names = names;
        }
    }
}

constexpr const char* kReportPage = "https://games.devnetik.de/match-report";

void declare_online(Builder& b) {
    b.page = "online", b.group = "Multiplayer";
    b.ini(Kind::Text, "player_name", "Player name")
        .with_help("Empty: the name of the class. Up to 24 bytes, without # and ;.")
        .with_check(accepted("player_name", "At most 24 bytes, without # and ;."));
    b.ini(Kind::Text, "master_server", "Master server")
        .with_help("host:port of the game list. Empty: only direct connections.")
        .with_check(accepted("master_server", "Use host:port, or leave it empty."));
    b.ini(Kind::Number, "net_port", "Host port").with_range(1, 65535).whole = true;
    b.ini(Kind::Choice, "net_speed", "Connection").with_choices({{"2", "DSL"}, {"1", "ISDN"}}).with_help(kNoEffect);
}

void declare_mods(Builder& b) {
    b.page = "mods", b.group = "";
    b.add(Kind::List, "mods", "Load order").with_help("Ticked mods are active, the top one wins.");
    b.add(Kind::Message, "mods_original", "Mods")
        .shown_when([](const Model& m) { return m.checked("original_mode"); })
        .value = "Original mode: no mods are loaded. The list can still be edited.";
    b.group = "Folder";
    b.add(Kind::Path, "mods_dir", "Mods folder")
        .stored("own", "", "mods_dir")
        .with_help("Empty: \"mods\" beside the launcher.")
        .with_check(passable);
}

// Into the game without the menu, multiplayer, cheats and the try list.
void declare_workshop_play(Builder& b) {
    b.page = "workshop", b.group = "Straight into the game";
    std::vector<Choice> classes = {{"", "(main menu)"}};
    classes.insert(classes.end(), hero_classes.begin(), hero_classes.end());
    b.sw(Kind::Choice, "-class", "Hero class").with_choices(classes);
    b.sw(Kind::Check, "-uw", "Underworld campaign");
    b.sw(Kind::Number, "-load", "Load save slot").with_range(0, 99).whole = true;
    b.sw(Kind::Text, "-tp", "Teleport to cell")
        .with_help("CX,CY or CX,CY,E (floor).")
        .with_check([](const Model&, const std::string& v) {
            const size_t commas = size_t(std::count(v.begin(), v.end(), ','));
            const bool ok = v.empty() ||
                            ((commas == 1 || commas == 2) && v.find_first_not_of("-0123456789, ") == std::string::npos);
            return ok ? std::string() : "Teleport needs CX,CY or CX,CY,E.";
        });
    b.sw(Kind::Text, "-daytime", "Daytime").with_help("HH:MM, sets clock and light.").with_check(passable);
    b.sw(Kind::Choice, "-weather", "Weather")
        .with_choices({{"", "From the sectors"}, {"rain", "Rain"}, {"fog", "Fog"}, {"snow", "Snow"}, {"none", "None"}});

    b.group = "Multiplayer without the menu";
    b.sw(Kind::Check, "-host", "Host a game");
    b.sw(Kind::Text, "-join", "Join this address").with_check(passable);
    b.sw(Kind::Text, "-session", "Session name").with_check(passable);
    b.sw(Kind::Number, "-max-players", "Players").with_range(2, 16).whole = true;
    b.sw(Kind::Choice, "-difficulty", "Difficulty").with_choices({{"", "(default)"}, {"0", "Bronze"}, {"1", "Silver"}});
    b.sw(Kind::Text, "-bind", "Bind IP").with_help("Network card a host listens on.").with_check(passable);

    b.group = "Cheats";
    b.sw(Kind::Check, "-cheat-kill", "One hit kills").disabled_when(not_in_original);
    b.sw(Kind::Check, "-cheat-god", "Invulnerable").disabled_when(not_in_original);
    b.sw(Kind::Check, "-cheat-arts", "All combat arts").disabled_when(not_in_original);
    b.sw(Kind::Check, "-cheat-menu", "Cheat, teleporter and developer tabs in the in-game menu")
        .disabled_when(not_in_original);
    b.sw(Kind::Choice, "-cheat-speed", "Walk speed")
        .with_choices({{"", "1x"}, {"2", "2x"}, {"3", "3x"}, {"5", "5x"}})
        .disabled_when(not_in_original);
    b.sw(Kind::Text, "-wear", "Wear items (type numbers)").disabled_when(not_in_original).with_check(passable);
    b.sw(Kind::Number, "-gold", "Gold").with_range(0, 2e9).disabled_when(not_in_original).whole = true;
    b.sw(Kind::Number, "-autosave-minutes", "Auto-save for this run (minutes)").with_range(0.05, 240);
}

void declare_workshop_engine(Builder& b) {
    b.page = "workshop", b.group = "Engine";
    b.sw(Kind::Check, "-mute", "No sound");
    b.sw(Kind::Choice, "-turbo", "Time lapse").with_choices({{"", "Off"}, {"4", "4x"}, {"8", "8x"}, {"16", "16x"}});
    b.sw(Kind::Number, "-zoom", "Zoom").with_range(0.25, 100).disabled_when(not_in_original);
    b.sw(Kind::Check, "-no-logos", "Skip logos").disabled_when(not_in_original);
    b.sw(Kind::Check, "-no-intro", "Skip new-game intro").disabled_when(not_in_original);
    b.sw(Kind::Choice, "-look", "Menu art")
        .with_choices({{"", "Add-on (as 2.28)"}, {"sacred", "First game"}})
        .disabled_when(not_in_original);
    b.sw(Kind::Number, "-slots", "Texture slots").with_range(1, 65535).with_help("Empty: 1024.").whole = true;
    b.sw(Kind::Path, "-original-saves", "Saves of the original")
        .with_help("Empty: Save in the game folder.")
        .with_check(passable);
    Control& more = b.add(Kind::Text, "args", "More switches").stored("own", "", "args").as_switch("", Form::Raw);
    more.with_help("Appended to the command line as written.").with_check([](const Model&, const std::string& v) {
        std::string ansi;
        return re::launcher::to_ansi(v, &ansi) ? "" : "This text has characters that cannot be passed to the game.";
    });

    b.group = "Test runs";
    Control& script = b.sw(Kind::Path, "-script", "Input script file").with_check(passable);
    script.path_kind = PathKind::OpenFile;
    script.filter = "Text files|*.txt|All files|*.*";
    script.arg.prefix = "@";
    b.sw(Kind::Check, "-script-input", "Keep mouse and keys live");
    b.sw(Kind::Check, "-realtime", "Real time");
    Control& shot = b.once(Kind::Path, "-shot", "Screenshot file (BMP)").with_check(passable);
    shot.path_kind = PathKind::SaveFile;
    shot.filter = "Bitmap|*.bmp|All files|*.*";
    b.once(Kind::Number, "-shot-at", "Shot after (seconds)").with_range(0, 1e9);
    b.once(Kind::Number, "-quit", "Quit after (seconds)").with_range(0, 1e9);
    b.once(Kind::Check, "-background", "Background: no focus, no sound").disabled_when([](const Model& m) {
        return m.value("quit").empty() ? "Only together with \"Quit after\": an unseen game needs an end." : "";
    });
}

void declare_workshop_autopilot(Builder& b) {
    b.page = "workshop", b.group = "Autopilot";
    b.once(Kind::Check, "-autopilot", "Play the start of the game headless");
    b.sw(Kind::Text, "-autopilot-seed", "Random seed").with_check(passable);
    std::vector<Choice> classes = hero_classes;
    classes[0] = {"", "Seraphim"};
    b.sw(Kind::Choice, "-autopilot-class", "Autopilot hero").with_choices(classes);
    b.sw(Kind::Text, "-autopilot-from", "From section").with_check(passable);
    b.sw(Kind::Path, "-routes", "Route folder").with_check(passable);
    b.sw(Kind::Path, "-autopilot-out", "Output folder").with_check(passable);

    b.group = "Showcase";
    b.sw(Kind::Check, "-showcase", "Watch the run in a window that does not take the focus");
    b.sw(Kind::Text, "-showcase-window", "Window x,y,w,h").with_check(passable);
    Control& speed = b.sw(Kind::Choice, "-showcase-speed", "Speed (showcase and recording)")
                         .with_choices({{"", "1x"},
                                        {"2", "2x"},
                                        {"4", "4x"},
                                        {"8", "8x"},
                                        {"16", "16x"},
                                        {"32", "32x"},
                                        {"64", "64x"},
                                        {"128", "128x"},
                                        {"max", "max"}});
    speed.editable = true;
    speed.with_check([](const Model&, const std::string& v) {
        const bool ok = v.empty() || v == "max" ||
                        (v.find_first_not_of("0123456789.") == std::string::npos && std::atof(v.c_str()) >= 1);
        return ok ? std::string() : "Speed needs a number from 1, or max.";
    });
    b.sw(Kind::Check, "-showcase-sound", "Sound (1x only)");
    b.sw(Kind::Check, "-showcase-hold", "Keep the window open at the end");
    b.sw(Kind::Check, "-showcase-nomusic", "No music (effects, atmosphere and speech stay)");
    Control& record = b.once(Kind::Path, "-showcase-record", "Record to MP4").with_check(passable);
    record.path_kind = PathKind::SaveFile;
    record.filter = "Video|*.mp4|All files|*.*";
#ifndef _WIN32
    record.disabled_when([](const Model&) { return std::string("Recording needs Direct3D 9 (Windows)."); });
#endif
}

}  // namespace

void Launcher::declare() {
    using re::launcher::join_path;
    texts.language = "en";  // the texts of this game are English only: no German frame around them
    re::launcher::IniSpec engine{"game", "sacred.ini"};
    engine.beside_only = true;  // the engine reads it beside itself only
    add_ini(engine);
    re::launcher::IniSpec own{"own", "launcher.ini"};
    own.read_unattended = true;  // the folder the setup or a test wrote
    add_ini(own);
    use_mods(join_path(dir(), "mods"), kEngineVersion, kLuaApiVersion);

    model.add_page("game", "Game");
    model.add_page("picture", "Picture");
    model.add_page("sound", "Sound");
    model.add_page("controls", "Controls");
    model.add_page("online", "Online");
    model.add_page("mods", "Mods");
    const bool developer = true;
    model.add_page("workshop", "Workshop", developer);

    Builder b{model, {}, {}, {}};  // every member named: clang warns otherwise
    declare_frame(b);
    declare_game(b);
    declare_picture(b);
    declare_sound(b);
    declare_controls(b);
    declare_online(b);
    add_match_report("online", "sacred", info.version, "ancaria", kReportPage).stored("game", "", "match_report");
    declare_mods(b);

    // The try list comes first in the workshop.
    b.page = "workshop", b.group = "Try a place";
    std::string list;
    re::launcher::read_file(join_path(dir(), "try.txt"), &list);
    places_ = parse_try_list(list);
    if (places_.empty()) {
        b.add(Kind::Message, "try_text", "Place").value = "No try.txt beside the launcher.";
    } else {
        std::vector<Choice> names;
        std::set<std::string> seen;
        for (size_t i = 0; i < places_.size(); ++i) {
            std::string name = places_[i].name;
            while (!seen.insert(name).second) name += " 2";
            names.push_back({std::to_string(i), name});
        }
        b.add(Kind::Choice, "try", "Place").with_choices(names).with_default("0");
        b.add(Kind::Message, "try_text", "About").value = places_[0].text;
        b.add(Kind::Button, "try_it", "Try it")
            .with_help("Saves, then starts there with the ticked cheats and without the other switches below.")
            .disabled_when([this](const Model&) { return play_problem(); });
    }
    declare_workshop_play(b);
    declare_workshop_engine(b);
    declare_workshop_autopilot(b);
}

}  // namespace sacred::launcher
