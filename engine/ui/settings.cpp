#include "ui/settings.h"

#include <cstdio>
#include <cstdlib>

#include "core/file.h"
#include "core/folders.h"
#include "flow/save_store.h"
#include "re/settings_keys.h"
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
    if (key == "key_layout") {
        for (const KeyLayout layout : {KeyLayout::Modern, KeyLayout::Original})
            if (value == kKeyLayoutNames[size_t(layout)]) s.key_layout = layout;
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

// The text of a line without the comment behind it: '#' and ';' start one behind a value too.
std::optional<std::string> line_value(const re::IniFile& ini, const std::string& key) {
    std::optional<std::string> value = ini.get("", key);
    if (!value) return value;
    const size_t comment = value->find_first_of("#;");
    if (comment != std::string::npos) value = re::trim(value->substr(0, comment));
    return value;
}

// An action without a valid line of its own takes the key of the layout, unless the player uses that key elsewhere.
void fill_missing_keys(const re::IniFile& ini, const UiSettings& base, UiSettings& s) {
    const KeyBinds defaults(base.key_layout);
    KeySlots chosen{};
    for (size_t i = 0; i < kKeyActionCount; ++i)
        for (size_t k = 0; k < 2; ++k) {
            const auto line = line_value(ini, k == 0 ? kKeyActions[i].id : kKeyActions[i].id2);
            const int vk = line ? key_code(*line) : -1;
            chosen[i][k] = vk == 0 || bind_key_allowed(vk) || base.keys.vk[i][k] != defaults.vk[i][k];
        }
    fill_keys(s.keys, chosen, s.key_layout, s.loot_key);
}

using Values = std::vector<std::pair<std::string, std::string>>;
constexpr const char* kOldResolutionKey = "resolution";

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
    out.emplace_back("key_layout", kKeyLayoutNames[size_t(s.key_layout)]);
    for (size_t i = 0; i < kKeyActionCount; ++i) {
        out.emplace_back(kKeyActions[i].id, key_name(s.keys.vk[i][0]));
        out.emplace_back(kKeyActions[i].id2, key_name(s.keys.vk[i][1]));
    }
}

bool apply_flag_setting(const std::string& key, const std::string& value, UiSettings& s) {
    const auto parsed = re::settings::parse_switch(value);
    if (!parsed) return false;
    const std::pair<const char*, bool UiSettings::*> fields[] = {
        {"vsync", &UiSettings::vsync},
        {re::settings::kIntegerScaleKey, &UiSettings::ui_integer},
        {"original_mode", &UiSettings::original_mode},
        {"skip_intro", &UiSettings::skip_intro},
        {"match_report", &UiSettings::match_report},
        {"cheats", &UiSettings::cheats},
        {"waypoint_map", &UiSettings::waypoint_map},
        {"export_original_saves", &UiSettings::export_original_saves},
        {"modern_autosave", &UiSettings::modern_autosave},
        {"autosave_wait_combat", &UiSettings::autosave_wait_combat},
        {"compare_tooltip", &UiSettings::compare_tooltip},
        {"achievements", &UiSettings::achievements},
        {"damage_meter", &UiSettings::damage_meter},
        {"minimap", &UiSettings::minimap},
        {"shared_chest", &UiSettings::shared_chest},
    };
    for (const auto& field : fields) {
        if (key != field.first) continue;
        s.*(field.second) = *parsed;
        return true;
    }
    return false;
}

bool apply_resolution(const std::string& value, UiSettings& s) {
    int w = 0, h = 0;
    char tail = 0;
    if (std::sscanf(value.c_str(), "%dx%d%c", &w, &h, &tail) != 2 || w < 320 || h < 240 || w > 16384 || h > 16384)
        return false;
    s.width = w;
    s.height = h;
    return true;
}

void apply_window_mode(const std::string& value, UiSettings& s) {
    if (value == "windowed")
        s.mode = WindowMode::Windowed;
    else if (value == "borderless")
        s.mode = WindowMode::Borderless;
    else if (value == "exclusive" || value == "fullscreen")
        s.mode = WindowMode::Exclusive;
}

void apply_ui_scale(const std::string& value, UiSettings& s) {
    if (value == "auto") {
        s.ui_scale = 0;
        return;
    }
    char* end = nullptr;
    const double factor = std::strtod(value.c_str(), &end);
    if (end && *end == 0 && factor >= 0.5 && factor <= 8) s.ui_scale = float(factor);
}

bool apply_display_setting(const std::string& key, const std::string& value, UiSettings& s) {
    int n = 0;
    if (key == kOldResolutionKey) return apply_resolution(value, s);
    if (key == "width") {
        if (parse_int(value, &n) && n >= 320 && n <= 16384) s.width = n;
        return true;
    }
    if (key == "height") {
        if (parse_int(value, &n) && n >= 240 && n <= 16384) s.height = n;
        return true;
    }
    if (key == "window") {
        apply_window_mode(value, s);
        return true;
    }
    if (key == "ui_scale") {
        apply_ui_scale(value, s);
        return true;
    }
    if (key == "music_volume") {
        if (parse_int(value, &n) && n >= 0 && n <= 100) s.music_volume = n;
        return true;
    }
    if (key == "renderer") {
        if (value == "auto" || value == "d3d9" || value == "metal" || value == "gdi") s.renderer = value;
        return true;
    }
    return false;
}

bool valid_master_server(const std::string& value) {
    if (value.size() > 128) return false;
    for (const char c : value)
        if ((c < 'a' || c > 'z') && (c < 'A' || c > 'Z') && (c < '0' || c > '9') && c != '.' && c != '-' && c != ':')
            return false;
    return true;
}

bool apply_network_setting(const std::string& key, const std::string& value, UiSettings& s) {
    int n = 0;
    if (key == "master_server") {
        // Nur Zeichen, die in "host:port" vorkommen; sonst bleibt der alte Wert.
        if (valid_master_server(value)) s.master_server = value;
        return true;
    }
    if (key == "player_name") {
        if (value.size() <= 24) s.player_name = value;
        return true;
    }
    if (key == "net_port") {
        if (parse_int(value, &n) && n >= 1 && n <= 65535) s.net_port = n;
        return true;
    }
    return false;
}

bool apply_other_setting(const std::string& key, const std::string& value, UiSettings& s) {
    int n = 0;
    if (key == "autosave_minutes") {
        if (parse_int(value, &n) && n >= 1 && n <= 60) s.autosave_minutes = n;
        return true;
    }
    if (key == "autosave_slots") {
        if (parse_int(value, &n) && n >= 1 && n <= kAutoSaveMaxSlots) s.autosave_slots = n;
        return true;
    }
    if (key == re::perf::kLevelKey) {
        s.performance_display = re::perf::level_from(value);
        return true;
    }
    if (key == re::perf::kCornerKey) {
        s.performance_corner = re::perf::corner_from(value);
        return true;
    }
    if (key == "menu_key") {
        const int vk = key_code(value);
        if (menu_key_allowed(vk)) s.menu_key = vk;
        return true;
    }
    return parse_loot_setting(key, value, s) || parse_key_setting(key, value, s);
}

// A broken value leaves s as it is.
void apply_setting(const std::string& key, const std::string& value, UiSettings& s) {
    if (apply_flag_setting(key, value, s) || apply_display_setting(key, value, s) ||
        apply_network_setting(key, value, s) || apply_other_setting(key, value, s))
        return;
    int n = 0;
    for (const OptKey& k : kOptKeys)
        if (key == k.name && parse_int(value, &n) && n >= k.lo && n <= k.hi) s.opt.*k.field = n;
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
            return "fullscreen";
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
        {re::settings::kWidthKey, std::to_string(s.width)},
        {re::settings::kHeightKey, std::to_string(s.height)},
        {"window", window_mode_key(s.mode)},
        {"vsync", flag(s.vsync)},
        {"ui_scale", scale},
        {re::settings::kIntegerScaleKey, flag(s.ui_integer)},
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
    out.emplace_back("cheats", flag(s.cheats));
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
    while (ini.remove("", kOldResolutionKey)) {
    }
    return settings_ini_text(ini);
}

namespace {}  // namespace

UiSettings parse_settings(const std::string& text, const UiSettings& base) {
    UiSettings s = base;
    const re::IniFile ini = settings_ini(text);
    if (const auto old_size = ini.get("", kOldResolutionKey)) apply_resolution(*old_size, s);
    for (const auto& known : settings_values(base)) {
        std::optional<std::string> value = line_value(ini, known.first);
        if (!value && known.first == re::settings::kIntegerScaleKey) value = line_value(ini, "ui_integer");
        if (value) apply_setting(known.first, *value, s);
    }
    fill_missing_keys(ini, base, s);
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
    player_file("achievements.json");  // it lies beside the ini (game/achievement_account.h)
    return player_file("sacred.ini");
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
