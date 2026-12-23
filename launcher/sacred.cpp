// What the launcher does for this game beside its controls (controls.cpp): the box, the two ini files, the game folder,
// the mod rules of the engine, the try list and the command line.
#include "sacred.h"

#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <exception>
#include <map>

#include "core/file.h"
#include "core/image.h"
#include "game_check.h"
#include "mods/mod_set.h"
#include "re/launcher/command.h"
#include "re/launcher/system.h"
#include "script/assembler.h"
#include "ui/bmp.h"
#include "ui/key_names.h"

extern const unsigned char sacred_title[], sacred_icon[];
extern const unsigned int sacred_title_size, sacred_icon_size;

namespace sacred::launcher {
namespace {

namespace ui = re::launcher::ui;
using re::launcher::Control;
using re::launcher::join_path;
using re::launcher::Kind;
using re::launcher::Severity;

std::wstring widen(const std::string& utf8) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), nullptr, 0);
    std::wstring out(size_t(n), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), &out[0], n);
    return out;
}

std::string narrow(const std::wstring& wide) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, wide.data(), int(wide.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(n), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, wide.data(), int(wide.size()), &out[0], n, nullptr, nullptr);
    return out;
}

std::string full_path(const std::string& path) {
    wchar_t buf[MAX_PATH] = {};
    const DWORD n = GetFullPathNameW(widen(path).c_str(), MAX_PATH, buf, nullptr);
    return n > 0 && n < MAX_PATH ? narrow(buf) : path;
}

std::string without_spaces(std::string s) {
    s.erase(std::remove(s.begin(), s.end(), ' '), s.end());
    return s;
}

// NetScript functions of the same name in two mods. The files come the least important mod first, a later one of
// another mod wins (script/script_tree.cpp).
void add_script_conflicts(const ModSet& set, std::vector<re::launcher::ModConflict>& out) {
    const auto name = [&set](int i) { return set.mods()[size_t(i)].name; };
    for (const std::string& dir : set.script_dirs()) {
        std::map<std::string, int> owner;
        for (const ModFile& file : set.script_files(dir)) {
            script::AsmResult r;
            try {
                const std::vector<uint8_t> raw = read_file(file.path);
                r = script::assemble(std::string(raw.begin(), raw.end()));
            } catch (const std::exception&) {
                continue;
            }
            for (const script::AsmFunction& f : r.functions) {
                if (!f.ok) continue;
                const auto it = owner.find(re::launcher::lower(f.name));
                if (it != owner.end() && it->second != file.mod)
                    out.push_back({"netscript " + dir + ": " + f.name, name(file.mod), name(it->second)});
                owner[re::launcher::lower(f.name)] = file.mod;
            }
        }
    }
}

}  // namespace

re::launcher::Info info() {
    return {"re-sacredgold", "Sacred Gold", RESACRED_VERSION, "SACRED", {"re-sacredgold", "sacred"}, true};
}

ui::Theme theme() {
    using ui::rgb;
    ui::Theme t;
    t.dark = rgb(0x1C1009);
    t.light = rgb(0xF3E7CC);
    t.main = rgb(0x8E1F1B);
    t.on_main = rgb(0xFFF3D6);
    t.hot = rgb(0xE6B54A);
    t.table = rgb(0x120B08);
    t.play = rgb(0xC41E24);
    t.on_play = rgb(0xFFFFFF);
    ui::decode_png(sacred_title, sacred_title_size, &t.title);
    ui::decode_png(sacred_icon, sacred_icon_size, &t.icon);
    t.name = "Sacred Gold";
    t.version = std::string("Launcher " RESACRED_VERSION ", engine ") + kEngineVersion;
    t.folder_hint = "The folder with Sacred.exe and the PAK and World subfolders.";
    return t;
}

std::string ini_value(const UiSettings& settings, const std::string& key) {
    for (const auto& line : settings_lines(format_settings(settings)))
        if (line.first == key) return line.second;
    return std::string();
}

std::vector<TryPlace> parse_try_list(const std::string& text) {
    std::vector<TryPlace> out;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        const std::string line = re::launcher::trim(text.substr(pos, end - pos));
        pos = end + 1;
        if (line.empty() || line[0] == '#') continue;
        std::string part[4];
        size_t from = 0;
        for (int i = 0; i < 4 && from <= line.size(); ++i) {
            size_t bar = line.find('|', from);
            if (bar == std::string::npos || i == 3) bar = line.size();
            part[i] = re::launcher::trim(line.substr(from, bar - from));
            from = bar + 1;
        }
        if (!part[0].empty() && !part[1].empty()) out.push_back({part[0], part[1], part[2], part[3]});
    }
    return out;
}

std::vector<std::string> try_arguments(const TryPlace& place) {
    std::string script =
        "await movie; +700:skip; await game; +1500:key enter; +900:key enter; +900:key enter; +900:key enter";
    if (!place.script.empty()) script += "; " + place.script;
    const std::vector<std::string> own = re::launcher::split_command_line(place.args);
    std::vector<std::string> out;
    // A line with its own -class wins (the first -class of a command line counts).
    if (std::find(own.begin(), own.end(), "-class") == own.end()) out = {"-class", "1"};
    out.insert(out.end(), {"-skipintro", "-script", script, "-script-input", "-realtime"});
    out.insert(out.end(), own.begin(), own.end());
    return out;
}

std::string View::key_name(const ui::KeyInput& input) const {
    return sacred::key_name(input.code);
}

re::launcher::Picture Launcher::title_picture() {
    std::string path;
    if (!folder_state().ok || !re::launcher::to_ansi(join_path(folder(), "PAK\\loading1.bmp"), &path)) return {};
    try {
        // The dark elf of the second loading screen (1024x768, on black), cut to stand on a narrow front.
        constexpr int kX = 30, kW = 410, kH = 720;
        const Image full = load_bmp(path);
        if (full.width < kX + kW || full.height < kH) return {};
        re::launcher::Picture out;
        out.width = kW;
        out.height = kH;
        out.argb.reserve(size_t(kW) * kH);
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x) out.argb.push_back(full.at(kX + x, y) | 0xFF000000u);
        return out;
    } catch (const std::exception&) {
        return {};
    }
}

std::vector<std::string> Launcher::folder_candidates() {
    return {re::launcher::setup_entry("re-sacredgold", "SacredDir"), re::launcher::gog_path("1207658688"), dir(),
            full_path(join_path(dir(), "..\\game"))};  // development: .local/bin beside .local/game
}

re::launcher::FolderState Launcher::check_folder(const std::string& folder) {
    if (folder.empty()) return {false, Severity::Error, tr("Choose the folder where Sacred Gold is installed.")};
    re::launcher::FolderState state = re::launcher::Launcher::check_folder(folder);  // exists, readable by the engine
    if (!state.ok) return state;
    const setup::GameCheck check = setup::check_game_dir(widen(folder));
    if (check.state == setup::GameState::Missing)
        return {false, Severity::Error,
                tr("No Sacred Gold installation in this folder (%1 is missing).", {narrow(check.missing)})};
    if (check.state != setup::GameState::Known)
        return {true, Severity::Warning,
                tr("Sacred Gold found, but this version is unknown (tested with GOG 2.28). It may not work.")};
    return {true, Severity::Ok, tr("Sacred Gold found (%1).", {narrow(check.version)})};
}

// sacred.ini is read the way the engine reads it: the last line wins, section lines and refused values count not.
std::optional<std::string> Launcher::read_value(const Control& control, const re::launcher::IniFile& ini,
                                                const re::launcher::IniRef& ref) {
    if (ref.ini != "game") {
        std::optional<std::string> value = re::launcher::Launcher::read_value(control, ini, ref);
        if (value && control.id == "script" && !value->empty() && value->front() == '@') value->erase(0, 1);
        return value;
    }
    const std::string text = ini.text();
    const auto lines = settings_lines(text);
    if (std::none_of(lines.begin(), lines.end(), [&](const auto& line) { return line.first == ref.key; }))
        return std::nullopt;
    return ini_value(parse_settings(text), ref.key);
}

bool Launcher::write_value(const Control& control, re::launcher::IniFile& ini, const std::string& ini_id) {
    if (ini_id != "game") return re::launcher::Launcher::write_value(control, ini, ini_id);
    Control c = control;
    int width = 0, height = 0;
    if (c.id == "resolution" && re::launcher::parse_size(c.value, &width, &height))
        c.value = std::to_string(width) + "x" + std::to_string(height);
    if (c.id == "loot_hide_types") c.value = without_spaces(c.value);
    if (c.kind == Kind::Keys && c.value.empty()) c.value = "none";  // an empty value would give the default key
    if (!re::launcher::Launcher::write_value(c, ini, ini_id)) return false;
    // A later line wins for the engine: a hand edited file with a key twice or below a [section].
    const std::string& key = c.ini[0].key;
    const std::string want = ini_value(parse_settings(key + " = " + c.normalized() + "\n"), key);
    if (ini_value(parse_settings(ini.text()), key) != want) ini.parse(ini.text() + key + " = " + c.normalized() + "\n");
    return true;
}

bool Launcher::launcher_switch(const std::string& name, const std::function<std::string()>& next) {
    if (name != "-mods") return false;
    mods_switch_ = next();
    return true;
}

void Launcher::loaded() {
    conflict_key_.clear();
    Control* mods_dir = model.find("mods_dir");
    if (!mods_switch_.empty()) {
        mods_dir->value = mods_dir->loaded = mods_switch_;  // for this run, not saved
        mods.scan(join_path(dir(), mods_switch_));
    } else if (!background() && mods_dir->value.empty()) {
        re::launcher::make_dirs(mods.dir());  // so that "Open the mods folder" has something to open
    }
    changed(std::string());
}

void Launcher::changed(const std::string& id) {
    if (!id.empty() && id != "try") return;
    const size_t at = size_t(std::atoi(model.value("try").c_str()));
    if (model.find("try") && at < places_.size()) model.find("try_text")->value = places_[at].text;
}

void Launcher::pressed(const std::string& id, re::launcher::Progress& /*progress*/) {
    if (id != "try_it") return;
    trying_ = std::atoi(model.value("try").c_str());
    play();
    trying_ = -1;
}

std::vector<std::string> Launcher::arguments() {
    std::vector<std::string> out{"-data", folder(), "-mods", mods.dir()};
    std::vector<std::string> rest;
    if (trying_ >= 0 && size_t(trying_) < places_.size()) {
        // The place decides; of the other switches only the ticked cheats come along.
        rest = try_arguments(places_[size_t(trying_)]);
        for (const Control& c : model.controls()) {
            if (c.id.rfind("cheat-", 0) != 0 || !model.disabled_reason(c).empty()) continue;
            if (c.kind == Kind::Check && c.checked()) rest.push_back("-" + c.id);
            if (c.kind != Kind::Check && !c.value.empty()) rest.insert(rest.end(), {"-" + c.id, c.value});
        }
    } else {
        rest = model.arguments();
        const auto tp = std::find(rest.begin(), rest.end(), "-tp");
        if (tp != rest.end() && tp + 1 != rest.end()) *(tp + 1) = without_spaces(*(tp + 1));
    }
    out.insert(out.end(), rest.begin(), rest.end());
    return out;
}

// The engine's own rules decide who wins: textures, tables, texts and files of its mod set, NetScript functions of the
// same name, and mods it skips because of "requires" or "incompatible" (a note without a loser).
std::vector<re::launcher::ModConflict> Launcher::mod_conflicts() {
    std::string game, root, ansi;
    std::vector<std::string> lines;
    std::vector<re::launcher::ModConflict> notes;
    std::string key = folder() + "|" + mods.dir();
    for (const re::launcher::Mod& m : mods.list()) {
        if (!m.enabled || !m.exists) continue;
        key += "|" + m.folder;
        if (re::launcher::to_ansi(m.folder, &ansi))
            lines.push_back(ansi);
        else
            notes.push_back({tr("\"%1\": the game cannot read this folder name.", {m.folder}), "", ""});
    }
    // ponytail: cached by folder names, the view asks on every frame; "Refresh" reads changed files again
    if (key == conflict_key_) return conflicts_;
    conflict_key_ = key;
    conflicts_ = notes;
    if (lines.empty() || !re::launcher::to_ansi(folder(), &game) || !re::launcher::to_ansi(mods.dir(), &root))
        return conflicts_;
    const auto set = ModSet::load_lines(game, root, lines, "launcher");
    const std::vector<ModInfo>& infos = set->mods();
    const auto name = [&infos](int i) { return infos[size_t(i)].name; };
    for (const ModProblem& p : set->problems())
        conflicts_.push_back({p.clash ? tr("\"%1\" is skipped: it is incompatible with \"%2\".", {p.mod, p.other})
                                      : tr("\"%1\" is skipped: it requires %2.", {p.mod, p.other}),
                              "", ""});
    for (const sacred::ModConflict& c : set->conflict_list())
        conflicts_.push_back({c.what, name(c.winner), name(c.loser)});
    add_script_conflicts(*set, conflicts_);
    return conflicts_;
}

}  // namespace sacred::launcher
