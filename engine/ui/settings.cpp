#include "ui/settings.h"

#include <cstdio>
#include <cstdlib>

#include "core/file.h"
#include "core/folders.h"
#include "flow/save_store.h"
#include "re/strings.h"
#include "ui/key_names.h"

namespace sacred {
namespace {

bool parse_int(const std::string& v, int* out) {
    if (v.empty()) return false;
    char* end = nullptr;
    const long n = std::strtol(v.c_str(), &end, 10);
    if (!end || *end != 0) return false;
    *out = int(n);
    return true;
}

struct OptKey {
    const char* name;
    int GameOptions::* field;
    int lo, hi;
};

// Reihenfolge der Datei; Grenzen wie im Optionsfenster des Originals.
const OptKey kOptKeys[] = {
    {"detail_level", &GameOptions::detail_level, 0, 2},
    {"map_alpha", &GameOptions::map_alpha, 0, 254},
    {"sfx_volume", &GameOptions::sfx_volume, 0, 125},
    {"voice_volume", &GameOptions::voice_volume, 0, 125},
    {"pickup_anim", &GameOptions::pickup_anim, 0, 1},
    {"pickup_auto", &GameOptions::pickup_auto, 0, 2},
    {"sound", &GameOptions::sound, 0, 1},
    {"sound_quality", &GameOptions::sound_quality, 0, 2},
    {"auto_track", &GameOptions::auto_track, 0, 1},
    {"autosave", &GameOptions::autosave, 0, 1},
    {"explore_map", &GameOptions::explore_map, 0, 1},
    {"violence", &GameOptions::violence, 0, 1},
    {"fsaa", &GameOptions::fsaa, 0, 1},
    {"net_speed", &GameOptions::net_speed, 1, 2},
    {"screen_quake", &GameOptions::screen_quake, 0, 1},
};

// Die Schlüssel des Lootfilters (loot_*, rules/loot_filter.h). true, wenn der Schlüssel einer davon ist, auch bei
// einem kaputten Wert (dann bleibt der alte).
bool parse_loot_setting(const std::string& key, const std::string& value, UiSettings& s) {
    int n = 0;
    if (key == "loot_filter") {
        rules::parse_loot_mode(value, &s.loot.mode);
    } else if (key == "loot_min_quality") {
        rules::parse_loot_tier(value, &s.loot.min_quality);
    } else if (key == "loot_hide_types") {
        rules::parse_loot_classes(value, &s.loot.hide_types);
    } else if (key == "loot_min_value") {
        if (parse_int(value, &n) && n >= 0 && n <= kLootMaxValue) s.loot.min_value = uint32_t(n);
    } else if (key == "loot_key") {
        const int vk = key_code(value);
        if (loot_key_allowed(vk)) s.loot_key = vk;
    } else {
        return false;
    }
    return true;
}

// Tastenbelegung und Quick cast (ui/key_binds.h).
bool parse_key_setting(const std::string& key, const std::string& value, UiSettings& s) {
    int n = 0;
    if (key == "quick_cast") {
        if (parse_int(value, &n) && (n == 0 || n == 1)) s.quick_cast = n != 0;
        return true;
    }
    for (size_t i = 0; i < kKeyActionCount; ++i)
        for (int k = 0; k < 2; ++k)
            if (key == (k == 0 ? kKeyActions[i].id : kKeyActions[i].id2)) {
                const int vk = key_code(value);
                if (vk == 0 || bind_key_allowed(vk)) s.keys.vk[i][k] = uint8_t(vk);
                return true;
            }
    return false;
}

using Values = std::vector<std::pair<std::string, std::string>>;

std::string flag(bool on) {
    return on ? "1" : "0";
}

void add_loot_values(const UiSettings& s, Values& out) {
    out.emplace_back("loot_filter", rules::loot_mode_name(s.loot.mode));
    out.emplace_back("loot_min_quality", rules::loot_tier_name(s.loot.min_quality));
    out.emplace_back("loot_hide_types", rules::format_loot_classes(s.loot.hide_types));
    out.emplace_back("loot_min_value", std::to_string(s.loot.min_value));
    out.emplace_back("loot_key", key_name(s.loot_key));
}

void add_key_values(const UiSettings& s, Values& out) {
    out.emplace_back("quick_cast", flag(s.quick_cast));
    for (size_t i = 0; i < kKeyActionCount; ++i) {
        out.emplace_back(kKeyActions[i].id, key_name(s.keys.vk[i][0]));
        out.emplace_back(kKeyActions[i].id2, key_name(s.keys.vk[i][1]));
    }
}

// A broken value leaves s as it is.
void apply_setting(const std::string& key, const std::string& value, UiSettings& s) {
    int n = 0;
    if (key == "resolution") {
        int w = 0, h = 0;
        char tail = 0;
        if (std::sscanf(value.c_str(), "%dx%d%c", &w, &h, &tail) == 2 && w >= 320 && h >= 240 && w <= 16384 &&
            h <= 16384) {
            s.width = w;
            s.height = h;
        }
    } else if (key == "window") {
        if (value == "windowed")
            s.mode = WindowMode::Windowed;
        else if (value == "borderless")
            s.mode = WindowMode::Borderless;
        else if (value == "exclusive")
            s.mode = WindowMode::Exclusive;
    } else if (key == "vsync") {
        if (parse_int(value, &n) && (n == 0 || n == 1)) s.vsync = n != 0;
    } else if (key == "ui_scale") {
        if (value == "auto") {
            s.ui_scale = 0;
        } else {
            char* e = nullptr;
            const double f = std::strtod(value.c_str(), &e);
            if (e && *e == 0 && f >= 0.5 && f <= 8) s.ui_scale = float(f);
        }
    } else if (key == "ui_integer") {
        if (parse_int(value, &n) && (n == 0 || n == 1)) s.ui_integer = n != 0;
    } else if (key == "music_volume") {
        if (parse_int(value, &n) && n >= 0 && n <= 100) s.music_volume = n;
    } else if (key == "original_mode") {
        if (parse_int(value, &n) && (n == 0 || n == 1)) s.original_mode = n != 0;
    } else if (key == "skip_intro") {
        if (parse_int(value, &n) && (n == 0 || n == 1)) s.skip_intro = n != 0;
    } else if (key == "renderer") {
        if (value == "auto" || value == "d3d9" || value == "metal" || value == "gdi") s.renderer = value;
    } else if (key == "master_server") {
        // Nur Zeichen, die in "host:port" vorkommen; sonst bleibt der alte Wert.
        bool ok = value.size() <= 128;
        for (char c : value)
            ok = ok && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' ||
                        c == '-' || c == ':');
        if (ok) s.master_server = value;
    } else if (key == "player_name") {
        if (value.size() <= 24) s.player_name = value;
    } else if (key == "net_port") {
        if (parse_int(value, &n) && n >= 1 && n <= 65535) s.net_port = n;
    } else if (key == "match_report") {
        if (parse_int(value, &n) && (n == 0 || n == 1)) s.match_report = n != 0;
    } else if (key == "waypoint_map") {
        if (parse_int(value, &n) && (n == 0 || n == 1)) s.waypoint_map = n != 0;
    } else if (key == "export_original_saves") {
        if (parse_int(value, &n) && (n == 0 || n == 1)) s.export_original_saves = n != 0;
    } else if (key == "modern_autosave") {
        if (parse_int(value, &n) && (n == 0 || n == 1)) s.modern_autosave = n != 0;
    } else if (key == "autosave_minutes") {
        if (parse_int(value, &n) && n >= 1 && n <= 60) s.autosave_minutes = n;
    } else if (key == "autosave_slots") {
        if (parse_int(value, &n) && n >= 1 && n <= kAutoSaveMaxSlots) s.autosave_slots = n;
    } else if (key == "autosave_wait_combat") {
        if (parse_int(value, &n) && (n == 0 || n == 1)) s.autosave_wait_combat = n != 0;
    } else if (key == "compare_tooltip") {
        if (parse_int(value, &n) && (n == 0 || n == 1)) s.compare_tooltip = n != 0;
    } else if (key == "achievements") {
        if (parse_int(value, &n) && (n == 0 || n == 1)) s.achievements = n != 0;
    } else if (key == "damage_meter") {
        if (parse_int(value, &n) && (n == 0 || n == 1)) s.damage_meter = n != 0;
    } else if (key == "minimap") {
        if (parse_int(value, &n) && (n == 0 || n == 1)) s.minimap = n != 0;
    } else if (key == re::perf::kLevelKey) {
        s.performance_display = re::perf::level_from(value);
    } else if (key == re::perf::kCornerKey) {
        s.performance_corner = re::perf::corner_from(value);
    } else if (key == "shared_chest") {
        if (parse_int(value, &n) && (n == 0 || n == 1)) s.shared_chest = n != 0;
    } else if (key == "menu_key") {
        const int vk = key_code(value);
        if (menu_key_allowed(vk)) s.menu_key = vk;
    } else if (!parse_loot_setting(key, value, s) && !parse_key_setting(key, value, s)) {
        for (const OptKey& k : kOptKeys)
            if (key == k.name && parse_int(value, &n) && n >= k.lo && n <= k.hi) s.opt.*k.field = n;
    }
}

constexpr const char* kNewFile =
    "# re-sacredgold: Einstellungen (vom Optionsmenü geschrieben)\n"
    "# master_server: Master-Server der Spielsuche als host:port. Noch festzulegen: leer lassen, dann gibt\n"
    "# es nur \"Direkt verbinden\" (Option -master host:port geht vor).\n";

// The file has no sections: a "[name]" line a player added counts for nothing and the keys below it count like all
// others. re::IniFile would put them into a section, so the header hides behind this comment mark while it has the
// text.
constexpr const char* kHidden = ";\x01";

// Calls edit with the text and the first character of every line that is not blank.
template <typename Edit>
std::string edit_lines(std::string text, Edit edit) {
    for (size_t at = 0; at < text.size();) {
        const size_t first = text.find_first_not_of(" \t", at);
        if (first != std::string::npos) edit(text, first);
        const size_t end = text.find('\n', at);
        if (end == std::string::npos) break;
        at = end + 1;
    }
    return text;
}

}  // namespace

const char* window_mode_key(WindowMode m) {
    switch (m) {
        case WindowMode::Windowed:
            return "windowed";
        case WindowMode::Borderless:
            return "borderless";
        case WindowMode::Exclusive:
            return "exclusive";
    }
    return "windowed";
}

std::vector<std::pair<std::string, std::string>> settings_values(const UiSettings& s) {
    char scale[32];
    if (s.ui_scale > 0)
        std::snprintf(scale, sizeof(scale), "%g", double(s.ui_scale));
    else
        std::snprintf(scale, sizeof(scale), "auto");
    Values out = {
        {"resolution", std::to_string(s.width) + "x" + std::to_string(s.height)},
        {"window", window_mode_key(s.mode)},
        {"vsync", flag(s.vsync)},
        {"ui_scale", scale},
        {"ui_integer", flag(s.ui_integer)},
        {"music_volume", std::to_string(s.music_volume)},
        {"skip_intro", flag(s.skip_intro)},
        {"original_mode", flag(s.original_mode)},
        {"renderer", s.renderer},
        {"master_server", s.master_server},
        {"player_name", s.player_name},
        {"net_port", std::to_string(s.net_port)},
        {"export_original_saves", flag(s.export_original_saves)},
        {"waypoint_map", flag(s.waypoint_map)},
        {"menu_key", key_name(s.menu_key)},
        {"modern_autosave", flag(s.modern_autosave)},
        {"autosave_minutes", std::to_string(s.autosave_minutes)},
        {"autosave_slots", std::to_string(s.autosave_slots)},
        {"autosave_wait_combat", flag(s.autosave_wait_combat)},
        {"compare_tooltip", flag(s.compare_tooltip)},
    };
    add_loot_values(s, out);
    out.emplace_back("achievements", flag(s.achievements));
    out.emplace_back("match_report", flag(s.match_report));
    out.emplace_back("shared_chest", flag(s.shared_chest));
    out.emplace_back("damage_meter", flag(s.damage_meter));
    out.emplace_back("minimap", flag(s.minimap));
    out.emplace_back(re::perf::kLevelKey, re::perf::kLevelNames[int(s.performance_display)]);
    out.emplace_back(re::perf::kCornerKey, re::perf::kCornerNames[int(s.performance_corner)]);
    add_key_values(s, out);
    for (const OptKey& k : kOptKeys) out.emplace_back(k.name, std::to_string(s.opt.*k.field));
    return out;
}

re::IniFile settings_ini(const std::string& text) {
    re::IniRules rules;
    rules.last_wins = true;
    rules.exact_keys = true;
    rules.keep_quotes = true;
    rules.line_end = "\n";
    re::IniFile ini(rules);
    ini.parse(edit_lines(text, [](std::string& t, size_t at) {
        if (t[at] == '[') t.insert(at, kHidden);
    }));
    return ini;
}

std::string settings_ini_text(const re::IniFile& ini) {
    return edit_lines(ini.text(), [](std::string& t, size_t at) {
        if (t.compare(at, 2, kHidden) == 0) t.erase(at, 2);
    });
}

std::string format_settings(const UiSettings& s, const std::string& existing) {
    re::IniFile ini = settings_ini(existing.empty() ? kNewFile : existing);
    for (const auto& [key, value] : settings_values(s)) {
        // A comment behind the old value stays, with the blanks before it.
        const std::string old = ini.get("", key).value_or("");
        size_t from = old.find_first_of("#;");
        if (from == std::string::npos) {
            ini.set("", key, value);
            continue;
        }
        while (from > 0 && (old[from - 1] == ' ' || old[from - 1] == '\t')) --from;
        const char* gap = from == 0 && !value.empty() ? " " : "";  // there was a comment and no value
        ini.set("", key, value + gap + old.substr(from));
    }
    return settings_ini_text(ini);
}

UiSettings parse_settings(const std::string& text, const UiSettings& base) {
    UiSettings s = base;
    const re::IniFile ini = settings_ini(text);
    for (const auto& known : settings_values(base)) {
        std::optional<std::string> value = ini.get("", known.first);
        if (!value) continue;
        // '#' and ';' start a comment behind a value too.
        const size_t comment = value->find_first_of("#;");
        if (comment != std::string::npos) value = re::trim(value->substr(0, comment));
        apply_setting(known.first, *value, s);
    }
    return s;
}

bool settings_file_used(const RunSwitches& run) {
    const bool scripted = run.script && !run.script_input;
    return run.ini_given || !(run.autopilot || run.shot || run.quit || run.background || scripted);
}

bool load_settings(const std::string& path, UiSettings* out) {
    std::string text;
    if (!re::read_file(re::native_path(path), &text)) return false;
    *out = parse_settings(text, *out);
    return true;
}

bool save_settings(const std::string& path, const UiSettings& s) {
    const std::string file = re::native_path(path);
    std::string existing;
    // A file that is there but cannot be read is not replaced, it may hold lines the engine does not know.
    if (re::file_exists(file) && !re::read_file(file, &existing)) return false;
    return re::write_file(file, format_settings(s, existing));
}

std::string default_settings_path() {
    return path_join(program_directory(), "sacred.ini");
}

namespace {

// The text behind the colon of the first "KEY : value" line of the original's Settings.cfg, nullptr without that line.
const char* original_setting(const std::string& cfg, const char* key) {
    for (size_t at = cfg.find(key); at != std::string::npos; at = cfg.find(key, at + 1)) {
        if (at != 0 && cfg[at - 1] != '\n') continue;
        const size_t colon = cfg.find(':', at);
        return colon == std::string::npos ? nullptr : cfg.c_str() + colon + 1;
    }
    return nullptr;
}

}  // namespace

bool original_shows_violence(const std::string& settings_cfg) {
    const char* value = original_setting(settings_cfg, "VIOLENCE");
    return value && std::atoi(value) != 2;
}

bool original_compat_video(const std::string& settings_cfg) {
    const char* value = original_setting(settings_cfg, "COMPAT_VIDEO");
    if (!value) return false;
    while (*value == ' ' || *value == '\t') ++value;
    return *value != '\0' && *value != '\r' && *value != '\n';
}

}  // namespace sacred
