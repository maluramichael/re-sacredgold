// The controls of the launcher: which setting of sacred.ini and which start switch of sacred.exe sits where.
// Two ways, kept apart: a setting is stored in sacred.ini (the engine reads it itself), a developer switch is kept in
// launcher.ini and appended to the command line; an empty one adds nothing. tests/test_launcher.cpp reads the switches
// from app/*.cpp and the keys from ui/settings and fails when one has no control.
#include "core/folders.h"
#include "mods/mod_set.h"
#include "re/launcher/performance.h"
#include "re/launcher/standard.h"
#include "re/launcher/system.h"
#include "sacred.h"
#include "ui/key_names.h"

namespace sacred::launcher {
namespace {

using re::launcher::Choice;
using re::launcher::Control;
using re::launcher::Kind;
using re::launcher::Model;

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

std::string passable(const Model&, const std::string& value) {
    return value.find('"') == std::string::npos ? "" : "Quotation marks are not allowed.";
}

// The engine keeps a value it does not accept as it was: accepted is only what it writes back unchanged.
std::function<std::string(const Model&, const std::string&)> accepted(const std::string& key, const std::string& why) {
    return [key, why](const Model&, const std::string& value) {
        const UiSettings next = parse_settings(key + " = " + value + "\n");
        return ini_value(next, key) == value ? std::string() : why;
    };
}

// Every key the engine names among those allowed.
std::vector<Choice> keys_allowed(bool (*allowed)(int)) {
    std::vector<Choice> out;
    for (int vk = 1; vk < 255; ++vk)
        if (allowed(vk)) out.push_back({key_name(vk), key_name(vk)});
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
    re::launcher::add_skip_intro(b.model, "game", "", b.defaults.skip_intro).with_help("No effect in original mode.");
    b.ini(Kind::Check, "explore_map", "Record explored map");
    b.ini(Kind::Check, "violence", "Show violence").with_help(kNoEffect);

    b.group = "Extras of the engine";
    b.ini(Kind::Check, "achievements", "Achievements").with_help("Never in original mode.");
    b.ini(Kind::Check, "shared_chest", "Shared chest for all heroes (F10 menu)").with_help("Never in original mode.");
    b.ini(Kind::Check, "damage_meter", "Damage meter").with_help("Never in original mode.");
    b.ini(Kind::Check, "minimap", "Minimap").with_help("Never in original mode.");
    b.ini(Kind::Check, "compare_tooltip", "Item tooltips compare with the worn item")
        .with_help("Never in original mode.");
    re::launcher::add_cheats(b.model, "game", "", b.defaults.cheats);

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
    re::launcher::add_window_size(b.model, "game", "", b.defaults.width, b.defaults.height)
        .formerly_joined("", "resolution");
    const bool supports_exclusive = true;
    re::launcher::add_window_mode(b.model, "game", "", supports_exclusive, "windowed")
        .formerly("", "window", {{"exclusive", "fullscreen"}});
    std::vector<std::string> renderer_values{"auto"};
#ifdef _WIN32
    renderer_values.push_back("d3d9");
#elif defined(__APPLE__)
    renderer_values.push_back("metal");
#endif
    renderer_values.push_back("gdi");
    re::launcher::add_renderer(b.model, "game", "", renderer_values, b.defaults.renderer);
    re::launcher::add_vsync(b.model, "game", "", b.defaults.vsync);

    b.group = "Interface";
    b.ini(Kind::Choice, "ui_scale", "Interface size")
        .with_choices({{"auto", "Auto (fit)"},
                       {"1", "1x"},
                       {"1.5", "1.5x"},
                       {"2", "2x"},
                       {"2.5", "2.5x"},
                       {"3", "3x"},
                       {"4", "4x"}});
    re::launcher::add_integer_scale(b.model, "game", "", b.defaults.ui_integer).formerly("", "ui_integer");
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
    re::launcher::add_volume(b.model, "game", "", re::settings::Volume::Music, b.defaults.music_volume);
    b.ini(Kind::Slider, "sfx_volume", "Effects").with_range(0, 125).whole = true;
    b.ini(Kind::Slider, "voice_volume", "Voices").with_range(0, 125).whole = true;
    b.group = "Device";
    b.ini(Kind::Check, "sound", "Sound");
    b.ini(Kind::Choice, "sound_quality", "Sound quality")
        .with_choices({{"0", "Low"}, {"1", "Medium"}, {"2", "High"}})
        .with_help(kNoEffect);
}

void declare_controls(Builder& b) {
    b.page = "controls", b.group = "Play";
    b.ini(Kind::Choice, "pickup_auto", "Collect filter")
        .with_choices({{"0", "Everything"}, {"1", "Selected loot"}, {"2", "Gold only"}})
        .with_help(
            "Collect (default A) takes nearby loot. Selected loot includes gold, runes, special potions and gear by "
            "level.");
    b.ini(Kind::Check, "pickup_anim", "Pick-up animation").with_help(kNoEffect);
    b.ini(Kind::Check, "auto_track", "Track the attacked enemy").with_help(kNoEffect);
    b.ini(Kind::Check, "waypoint_map", "Waystones: choose the destination on the world map")
        .with_help("Never in original mode.");
    b.ini(Kind::Check, "quick_cast", "Quick cast")
        .with_help("The key of a combat art slot casts at the pointer. Never in original mode.");
    re::launcher::add_menu_key(b.model, "game", "", key_name(b.defaults.menu_key));

    b.ini(Kind::Choice, "key_layout", "Key layout")
        .with_choices({{"modern", "re-sacredgold"}, {"original", "Original 2.28"}})
        .with_help(
            "Original: F combat arts, C combos, H help, F1 to F6 bound arts, Ctrl+X and Ctrl+Z quick load and save. "
            "Keys you changed stay. Original mode always takes the original layout.");

    // Two keys per action; "none" is free.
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

}  // namespace

void Launcher::declare() {
    using re::launcher::join_path;
    texts.language = "en";  // the texts of this game are English only: no German frame around them
    const re::launcher::IniSpec engine{"game", "sacred.ini"};
    add_ini(engine);
    re::launcher::IniSpec own{"own", "launcher.ini"};
    own.read_unattended = true;  // the folder the setup or a test wrote
    add_ini(own);
    const std::string data = program_directory_for(dir());
    // Inside a macOS app the log is not beside the launcher in the bundle either.
    if (data != dir()) info.log_file = re::data_file(info.id, data, info.log_file);
    use_mods(join_path(data, "mods"), kEngineVersion, kLuaApiVersion);

    re::launcher::add_standard_page(model, "game");
    re::launcher::add_standard_page(model, "picture");
    re::launcher::add_standard_page(model, "sound");
    re::launcher::add_standard_page(model, "controls");
    re::launcher::add_standard_page(model, "online");
    re::launcher::add_standard_page(model, "mods");

    Builder b{model, {}, {}, {}};  // every member named: clang warns otherwise
    declare_frame(b);
    declare_game(b);
    declare_picture(b);
    declare_sound(b);
    declare_controls(b);
    declare_online(b);
    add_match_report("online", "sacred", info.version, "ancaria", kReportPage).stored("game", "", "match_report");
    declare_mods(b);
}

}  // namespace sacred::launcher
