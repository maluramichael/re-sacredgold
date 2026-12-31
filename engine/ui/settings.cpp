#include "ui/settings.h"

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <vector>

#include "core/file.h"
#include "flow/save_store.h"
#include "ui/key_names.h"

namespace sacred {
namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
    return s.substr(a, b - a);
}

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

std::string format_key_settings(const UiSettings& s) {
    std::string out = std::string("quick_cast = ") + (s.quick_cast ? "1" : "0") + "\n";
    for (size_t i = 0; i < kKeyActionCount; ++i) {
        out += std::string(kKeyActions[i].id) + " = " + key_name(s.keys.vk[i][0]) + "\n";
        out += std::string(kKeyActions[i].id2) + " = " + key_name(s.keys.vk[i][1]) + "\n";
    }
    return out;
}

std::string format_loot_settings(const UiSettings& s) {
    std::string out;
    out += std::string("loot_filter = ") + rules::loot_mode_name(s.loot.mode) + "\n";
    out += std::string("loot_min_quality = ") + rules::loot_tier_name(s.loot.min_quality) + "\n";
    out += "loot_hide_types = " + rules::format_loot_classes(s.loot.hide_types) + "\n";
    out += "loot_min_value = " + std::to_string(s.loot.min_value) + "\n";
    out += "loot_key = " + key_name(s.loot_key) + "\n";
    return out;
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

std::string format_settings(const UiSettings& s) {
    char buf[1024];
    char scale[32];
    if (s.ui_scale > 0)
        std::snprintf(scale, sizeof(scale), "%g", double(s.ui_scale));
    else
        std::snprintf(scale, sizeof(scale), "auto");
    std::snprintf(
        buf, sizeof(buf),
        "# re-sacredgold: Einstellungen (vom Optionsmenü geschrieben)\n"
        "resolution = %dx%d\n"
        "window = %s\n"
        "vsync = %d\n"
        "ui_scale = %s\n"
        "ui_integer = %d\n"
        "music_volume = %d\n"
        "skip_intro = %d\n"
        "original_mode = %d\n"
        "renderer = %s\n"
        "# Mehrspieler: Master-Server der Spielsuche als host:port. Noch festzulegen: leer lassen, dann gibt\n"
        "# es nur \"Direkt verbinden\" (Option -master host:port geht vor).\n"
        "master_server = %s\n"
        "player_name = %s\n"
        "net_port = %d\n"
        "export_original_saves = %d\n"
        "waypoint_map = %d\n",
        s.width, s.height, window_mode_key(s.mode), s.vsync ? 1 : 0, scale, s.ui_integer ? 1 : 0, s.music_volume,
        s.skip_intro ? 1 : 0, s.original_mode ? 1 : 0, s.renderer.c_str(), s.master_server.c_str(),
        s.player_name.c_str(), s.net_port, s.export_original_saves ? 1 : 0, s.waypoint_map ? 1 : 0);
    std::string out = buf;
    out += "menu_key = " + key_name(s.menu_key) + "\n";
    out += "modern_autosave = " + std::to_string(s.modern_autosave ? 1 : 0) + "\n";
    out += "autosave_minutes = " + std::to_string(s.autosave_minutes) + "\n";
    out += "autosave_slots = " + std::to_string(s.autosave_slots) + "\n";
    out += "autosave_wait_combat = " + std::to_string(s.autosave_wait_combat ? 1 : 0) + "\n";
    out += std::string("compare_tooltip = ") + (s.compare_tooltip ? "1" : "0") + "\n";
    out += format_loot_settings(s);
    out += std::string("achievements = ") + (s.achievements ? "1" : "0") + "\n";
    out += std::string("match_report = ") + (s.match_report ? "1" : "0") + "\n";
    out += std::string("shared_chest = ") + (s.shared_chest ? "1" : "0") + "\n";
    out += std::string("damage_meter = ") + (s.damage_meter ? "1" : "0") + "\n";
    out += std::string("minimap = ") + (s.minimap ? "1" : "0") + "\n";
    out += std::string(re::perf::kLevelKey) + " = " + re::perf::kLevelNames[int(s.performance_display)] + "\n";
    out += std::string(re::perf::kCornerKey) + " = " + re::perf::kCornerNames[int(s.performance_corner)] + "\n";
    out += format_key_settings(s);
    for (const OptKey& k : kOptKeys) out += std::string(k.name) + " = " + std::to_string(s.opt.*k.field) + "\n";
    return out;
}

std::vector<std::pair<std::string, std::string>> settings_lines(const std::string& text) {
    std::vector<std::pair<std::string, std::string>> out;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(pos, end - pos);
        pos = end + 1;
        const size_t hash = line.find_first_of("#;");  // Kommentar wie silver.ini (re-silver)
        if (hash != std::string::npos) line.resize(hash);
        const size_t eq = line.find('=');
        if (eq != std::string::npos) out.emplace_back(trim(line.substr(0, eq)), trim(line.substr(eq + 1)));
    }
    return out;
}

UiSettings parse_settings(const std::string& text, const UiSettings& base) {
    UiSettings s = base;
    for (const auto& line : settings_lines(text)) {
        const std::string& key = line.first;
        const std::string& value = line.second;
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
    return s;
}

bool settings_file_used(const RunSwitches& run) {
    const bool scripted = run.script && !run.script_input;
    return run.ini_given || !(run.autopilot || run.shot || run.quit || run.background || scripted);
}

bool load_settings(const std::string& path, UiSettings* out) {
    if (!file_exists(path)) return false;
    try {
        const std::vector<uint8_t> data = read_file(path);
        *out = parse_settings(std::string(data.begin(), data.end()), *out);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

bool save_settings(const std::string& path, const UiSettings& s) {
    try {
        const std::string text = format_settings(s);
        write_file(path, std::vector<uint8_t>(text.begin(), text.end()));
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

std::string default_settings_path() {
    return path_join(re::executable_dir(), "sacred.ini");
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
