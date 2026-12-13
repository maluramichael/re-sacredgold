#include "controls.h"

#include <cstdio>
#include <cstdlib>

#include "resource.h"

namespace sacred::launcher {
namespace {

#define INI(key, field, id)        \
    IniControl {                   \
        key, Field::field, id, #id \
    }
#define SW(name, field, id)         \
    SwitchControl {                 \
        name, Field::field, id, #id \
    }

IniControl number(IniControl c, int lo, int hi) {
    c.lo = lo, c.hi = hi;
    return c;
}
IniControl choices(IniControl c, std::vector<FieldChoice> list) {
    c.choices = std::move(list);
    return c;
}
SwitchControl range(SwitchControl c, double lo, double hi) {
    c.lo = lo, c.hi = hi;
    return c;
}
SwitchControl choices(SwitchControl c, std::vector<FieldChoice> list) {
    c.choices = std::move(list);
    return c;
}
SwitchControl not_original(SwitchControl c) {
    c.changes_original = true;
    return c;
}

// Tasten, die das interne Menü öffnen dürfen (ui/key_names.h menu_key_allowed), mit der Vorgabe F10 vorn.
std::vector<FieldChoice> menu_key_choices() {
    return {{"F10", L"F10"},
            {"F1", L"F1"},
            {"F2", L"F2"},
            {"F3", L"F3"},
            {"F4", L"F4"},
            {"F5", L"F5"},
            {"F6", L"F6"},
            {"F7", L"F7"},
            {"F11", L"F11"},
            {"F12", L"F12"},
            {"Insert", L"Insert"},
            {"Delete", L"Delete"},
            {"Home", L"Home"},
            {"End", L"End"},
            {"Pause", L"Pause"},
            {"ScrollLock", L"Scroll Lock"},
            {"Backquote", L"` (left of 1)"}};
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

// Ganze Zahl mit höchstens 9 Ziffern, auch negativ.
bool whole(const std::string& s, long* out) {
    const size_t start = !s.empty() && s[0] == '-' ? 1 : 0;
    if (s.size() == start || s.size() > start + 9) return false;
    for (size_t i = start; i < s.size(); ++i)
        if (s[i] < '0' || s[i] > '9') return false;
    *out = std::strtol(s.c_str(), nullptr, 10);
    return true;
}

std::string quoted(const std::string& value) {
    if (value.find_first_of(" \t") == std::string::npos) return value;
    // Backslashes vor dem schließenden Anführungszeichen verdoppeln, sonst maskieren sie es.
    size_t tail = 0;
    while (tail < value.size() && value[value.size() - 1 - tail] == '\\') ++tail;
    return "\"" + value + std::string(tail, '\\') + "\"";
}

}  // namespace

const std::vector<IniControl>& ini_controls() {
    static const std::vector<IniControl> list = {
        // Spiel
        INI("skip_intro", Check, IDC_SKIP_INTRO),
        INI("original_mode", Check, IDC_ORIGINAL),
        INI("autosave", Check, IDC_AUTOSAVE),
        INI("modern_autosave", Check, IDC_AUTOSAVE_MODERN),
        number(INI("autosave_minutes", Number, IDC_AUTOSAVE_MINUTES), 1, 60),
        number(INI("autosave_slots", Number, IDC_AUTOSAVE_SLOTS), 1, 10),
        INI("autosave_wait_combat", Check, IDC_AUTOSAVE_WAIT_COMBAT),
        INI("export_original_saves", Check, IDC_EXPORT_ORIGINAL_SAVES),
        INI("explore_map", Check, IDC_EXPLORE_MAP),
        INI("violence", Check, IDC_VIOLENCE),
        INI("sound", Check, IDC_SOUND),
        choices(INI("sound_quality", Choice, IDC_SOUND_QUALITY), {{"0", L"Low"}, {"1", L"Medium"}, {"2", L"High"}}),
        number(INI("music_volume", Number, IDC_MUSIC_VOLUME), 0, 100),
        number(INI("sfx_volume", Number, IDC_SFX_VOLUME), 0, 125),
        number(INI("voice_volume", Number, IDC_VOICE_VOLUME), 0, 125),
        INI("master_server", Text, IDC_MASTER),
        INI("player_name", Text, IDC_PLAYER),
        number(INI("net_port", Number, IDC_NETPORT), 1, 65535),
        choices(INI("net_speed", Choice, IDC_NET_SPEED), {{"2", L"DSL"}, {"1", L"ISDN"}}),
        // Grafik
        INI("resolution", Resolution, IDC_RES),
        choices(INI("window", Choice, IDC_MODE), {{"windowed", L"Window"},
                                                  {"borderless", L"Borderless full screen"},
                                                  {"exclusive", L"Exclusive full screen"}}),
        choices(INI("renderer", Choice, IDC_RENDERER),
                {{"auto", L"Automatic"}, {"d3d9", L"Direct3D 9"}, {"gdi", L"GDI (software)"}}),
        choices(INI("ui_scale", Choice, IDC_SCALE), {{"auto", L"Auto (fit)"},
                                                     {"1", L"1x"},
                                                     {"1.5", L"1.5x"},
                                                     {"2", L"2x"},
                                                     {"2.5", L"2.5x"},
                                                     {"3", L"3x"},
                                                     {"4", L"4x"}}),
        INI("ui_integer", Check, IDC_INTEGER),
        INI("vsync", Check, IDC_VSYNC),
        choices(INI("detail_level", Choice, IDC_DETAIL), {{"0", L"Low"}, {"1", L"Medium"}, {"2", L"High"}}),
        INI("fsaa", Check, IDC_FSAA),
        number(INI("map_alpha", Number, IDC_MAP_ALPHA), 0, 254),
        // Steuerung
        choices(INI("pickup_auto", Choice, IDC_PICKUP_AUTO),
                {{"0", L"Everything"}, {"1", L"Gold and unique items"}, {"2", L"Gold only"}}),
        INI("pickup_anim", Check, IDC_PICKUP_ANIM),
        INI("auto_track", Check, IDC_AUTO_TRACK),
        INI("waypoint_map", Check, IDC_WAYPOINT_MAP),
        INI("compare_tooltip", Check, IDC_COMPARE_TOOLTIP),
        // Lootfilter (Karte 3348): Namen ungewollter Beute am Boden; die Namen der Werte sind die der sacred.ini
        choices(INI("loot_filter", Choice, IDC_LOOT_MODE), {{"off", L"Off"}, {"dim", L"Dimmed"}, {"hide", L"Hidden"}}),
        choices(INI("loot_min_quality", Choice, IDC_LOOT_QUALITY),
                {{"normal", L"Normal"}, {"magic", L"Magic"}, {"rare", L"Rare"}, {"unique", L"Unique"}}),
        INI("achievements", Check, IDC_ACHIEVEMENTS),
        INI("shared_chest", Check, IDC_SHARED_CHEST),
        INI("damage_meter", Check, IDC_DAMAGE_METER),
        INI("minimap", Check, IDC_MINIMAP),
        // Taste des internen Menüs im Spiel
        choices(INI("menu_key", Choice, IDC_MENU_KEY), menu_key_choices()),
    };
    return list;
}

const std::vector<SwitchControl>& switch_controls() {
    static const std::vector<SwitchControl> list = {
        // Direkt ins Spiel
        choices(SW("-class", Choice, IDC_DEV_CLASS), {{"", L"(main menu)"},
                                                      {"1", L"Seraphim"},
                                                      {"2", L"Gladiator"},
                                                      {"3", L"Battle Mage"},
                                                      {"4", L"Dark Elf"},
                                                      {"5", L"Wood Elf"},
                                                      {"6", L"Vampiress"},
                                                      {"8", L"Dwarf"},
                                                      {"9", L"Daemon"}}),
        SW("-uw", Check, IDC_DEV_UW),
        range(SW("-load", Number, IDC_DEV_LOAD), 0, 99),
        SW("-tp", Cell, IDC_DEV_TP),
        choices(SW("-turbo", Choice, IDC_DEV_TURBO), {{"", L"Off"}, {"4", L"4x"}, {"8", L"8x"}, {"16", L"16x"}}),
        not_original(range(SW("-zoom", Decimal, IDC_DEV_ZOOM), 0.25, 0)),
        not_original(SW("-no-logos", Check, IDC_DEV_NO_LOGOS)),
        not_original(SW("-no-intro", Check, IDC_DEV_NO_INTRO)),
        SW("-mute", Check, IDC_DEV_MUTE),
        // Cheats (Reiter Try)
        not_original(SW("-cheat-kill", Check, IDC_DEV_CHEAT_KILL)),
        not_original(SW("-cheat-god", Check, IDC_DEV_CHEAT_GOD)),
        not_original(SW("-cheat-arts", Check, IDC_DEV_CHEAT_ARTS)),
        not_original(SW("-cheat-menu", Check, IDC_DEV_CHEAT_MENU)),
        not_original(choices(SW("-cheat-speed", Choice, IDC_DEV_CHEAT_SPEED),
                             {{"", L"1x"}, {"2", L"2x"}, {"3", L"3x"}, {"5", L"5x"}})),
        // Abstand des Auto-Saves nur für diesen Lauf (Minuten, auch kürzer als die Einstellung erlaubt; Reiter Try)
        range(SW("-autosave-minutes", Decimal, IDC_DEV_AUTOSAVE_MINUTES), 0.05, 240),
        // Mehrspieler ohne Menü
        SW("-host", Check, IDC_DEV_HOST),
        SW("-join", Text, IDC_DEV_JOIN),
        SW("-session", Text, IDC_DEV_SESSION),
        range(SW("-max-players", Number, IDC_DEV_MAX_PLAYERS), 2, 16),
        choices(SW("-difficulty", Choice, IDC_DEV_DIFFICULTY),
                {{"", L"(default)"}, {"0", L"Bronze"}, {"1", L"Silver"}}),
        SW("-bind", Text, IDC_DEV_BIND),
        // Testläufe
        SW("-script", OpenFile, IDC_DEV_SCRIPT),
        SW("-script-input", Check, IDC_DEV_SCRIPT_INPUT),
        SW("-realtime", Check, IDC_DEV_REALTIME),
        SW("-shot", SaveFile, IDC_DEV_SHOT),
        range(SW("-shot-at", Decimal, IDC_DEV_SHOT_AT), 0, 0),
        range(SW("-quit", Decimal, IDC_DEV_QUIT), 0, 0),
        SW("-background", Check, IDC_DEV_BACKGROUND),
        SW("-daytime", Text, IDC_DEV_DAYTIME),
        not_original(SW("-wear", Text, IDC_DEV_WEAR)),
        not_original(range(SW("-gold", Number, IDC_DEV_GOLD), 0, 0)),
        choices(SW("-weather", Choice, IDC_DEV_WEATHER),
                {{"", L"From the sectors"}, {"rain", L"Rain"}, {"fog", L"Fog"}, {"snow", L"Snow"}, {"none", L"None"}}),
        // Darstellung und Speicher
        not_original(
            choices(SW("-look", Choice, IDC_DEV_LOOK), {{"", L"Add-on (as 2.28)"}, {"sacred", L"First game"}})),
        range(SW("-slots", Number, IDC_DEV_SLOTS), 1, 65535),
        // Ordner der Spielstände des Originals; leer: Save im Spielordner
        SW("-original-saves", Text, IDC_DEV_ORIGINAL_SAVES),
        // Autopilot und Schaufenster (docs/durchspielen.md)
        SW("-autopilot", Check, IDC_DEV_AUTOPILOT),
        SW("-showcase", Check, IDC_DEV_SHOWCASE),
        SW("-showcase-window", Text, IDC_DEV_SHOWCASE_WINDOW),
        choices(SW("-showcase-speed", Choice, IDC_DEV_SHOWCASE_SPEED), {{"", L"1x"},
                                                                        {"2", L"2x"},
                                                                        {"4", L"4x"},
                                                                        {"8", L"8x"},
                                                                        {"16", L"16x"},
                                                                        {"32", L"32x"},
                                                                        {"64", L"64x"},
                                                                        {"128", L"128x"},
                                                                        {"max", L"max"}}),
        SW("-showcase-sound", Check, IDC_DEV_SHOWCASE_SOUND),
        SW("-showcase-hold", Check, IDC_DEV_SHOWCASE_HOLD),
        SW("-routes", Text, IDC_DEV_ROUTES),
        SW("-autopilot-out", Text, IDC_DEV_AUTOPILOT_OUT),
        SW("-autopilot-from", Text, IDC_DEV_AUTOPILOT_FROM),
        SW("-showcase-record", Text, IDC_DEV_AUTOPILOT_RECORD),
        range(SW("-showcase-speed", Decimal, IDC_DEV_RECORD_TEMPO), 1, 0),
        SW("-autopilot-seed", Text, IDC_DEV_AUTOPILOT_SEED),
        choices(SW("-autopilot-class", Choice, IDC_DEV_AUTOPILOT_CLASS), {{"", L"Seraphim"},
                                                                          {"2", L"Gladiator"},
                                                                          {"3", L"Battle Mage"},
                                                                          {"4", L"Dark Elf"},
                                                                          {"5", L"Wood Elf"},
                                                                          {"6", L"Vampiress"},
                                                                          {"8", L"Dwarf"},
                                                                          {"9", L"Daemon"}}),
    };
    return list;
}

const std::vector<SwitchAlias>& switch_aliases() {
    static const std::vector<SwitchAlias> list = {
        {"-data", "IDC_GAME"},         {"-mods", "IDC_MODS_DIR"},         {"-res", "IDC_RES"},
        {"-fullscreen", "IDC_MODE"},   {"-exclusive", "IDC_MODE"},        {"-vsync", "IDC_VSYNC"},
        {"-renderer", "IDC_RENDERER"}, {"-original", "IDC_ORIGINAL"},     {"-skipintro", "IDC_SKIP_INTRO"},
        {"-master", "IDC_MASTER"},     {"-name", "IDC_PLAYER"},           {"-port", "IDC_NETPORT"},
        {"-menukey", "IDC_MENU_KEY"},  {"-loot-filter", "IDC_LOOT_MODE"},
    };
    return list;
}

std::string ini_value(const UiSettings& s, const std::string& key) {
    const std::string text = format_settings(s);
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        const std::string line = text.substr(pos, end - pos);
        pos = end + 1;
        const size_t eq = line.find('=');
        if (eq == std::string::npos || line[0] == '#') continue;
        if (trim(line.substr(0, eq)) == key) return trim(line.substr(eq + 1));
    }
    return std::string();
}

bool set_ini_value(UiSettings* s, const std::string& key, const std::string& value) {
    if (value.find_first_of("\r\n") != std::string::npos) return false;
    const UiSettings next = parse_settings(key + " = " + value + "\n", *s);
    // Die Engine übergeht ungültige Werte: angenommen ist nur, was sie genauso wieder schreibt.
    if (ini_value(next, key) != value) return false;
    *s = next;
    return true;
}

bool check_switch_value(const SwitchControl& c, const std::string& in, std::string* out, std::string* error) {
    const std::string v = trim(in);
    out->clear();
    if (v.empty() || (c.field == Field::Check && v == "0")) return true;
    auto fail = [error](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    // Anführungszeichen zerlegen Laufzeit und Windows nicht in jedem Fall gleich.
    if (v.find_first_of("\"\r\n") != std::string::npos) return fail("Quotation marks are not allowed.");
    const std::string name = c.name;
    switch (c.field) {
        case Field::Check:
            if (v != "1") return fail(name + " is a checkbox.");
            break;
        case Field::Choice: {
            bool known = false;
            for (const FieldChoice& f : c.choices) known = known || v == f.value;
            if (!known) return fail(name + " does not offer \"" + v + "\".");
            break;
        }
        case Field::Number: {
            long n = 0;
            if (!whole(v, &n) || n < long(c.lo) || n > long(c.hi))
                return fail(name + " needs a number from " + std::to_string(long(c.lo)) + " to " +
                            std::to_string(long(c.hi)) + ".");
            break;
        }
        case Field::Decimal: {
            char* end = nullptr;
            const double d = std::strtod(v.c_str(), &end);
            if (v.find_first_not_of("0123456789.") != std::string::npos || !end || *end != 0 || d < c.lo) {
                char least[32];
                std::snprintf(least, sizeof(least), "%g", c.lo);
                return fail(name + " needs a number of at least " + least + " (with a dot, e.g. 1.5).");
            }
            break;
        }
        case Field::Cell: {
            std::string list;
            size_t pos = 0;
            int parts = 0;
            while (pos <= v.size()) {
                size_t comma = v.find(',', pos);
                if (comma == std::string::npos) comma = v.size();
                long n = 0;
                if (!whole(trim(v.substr(pos, comma - pos)), &n)) return fail(name + " needs CX,CY or CX,CY,E.");
                list += (parts++ ? "," : "") + std::to_string(n);
                pos = comma + 1;
            }
            if (parts < 2 || parts > 3) return fail(name + " needs CX,CY or CX,CY,E.");
            *out = list;
            return true;
        }
        default:
            break;
    }
    *out = v;
    return true;
}

std::string developer_arguments(const std::map<std::string, std::string>& values, bool original_mode) {
    std::string args;
    for (const SwitchControl& c : switch_controls()) {
        const auto it = values.find(c.name);
        if (it == values.end() || (original_mode && c.changes_original)) continue;
        std::string v;
        if (!check_switch_value(c, it->second, &v, nullptr) || v.empty()) continue;
        if (!args.empty()) args += ' ';
        args += c.name;
        if (c.field == Field::Check) continue;
        // -script @DATEI: Eingaben aus einer Datei (engine/flow/script.h).
        if (std::string(c.name) == "-script" && v[0] != '@') v = "@" + v;
        args += ' ' + quoted(v);
    }
    return args;
}

}  // namespace sacred::launcher
