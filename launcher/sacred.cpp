// What the launcher does for this game beside its controls (controls.cpp): the box, the two ini files, the game folder,
// the mod rules of the engine and the command line.
#include "sacred.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <climits>
#endif

#include <algorithm>
#include <exception>
#include <map>

#include "core/file.h"
#include "core/folders.h"
#include "game_check.h"
#include "mods/mod_set.h"
#include "re/launcher/command.h"
#include "re/launcher/system.h"
#include "script/assembler.h"
#include "ui/key_names.h"

extern const unsigned char sacred_title[], sacred_lettering[], sacred_spine[], sacred_icon[];
extern const unsigned int sacred_title_size, sacred_lettering_size, sacred_spine_size, sacred_icon_size;

namespace sacred::launcher {
namespace {

namespace ui = re::launcher::ui;
using re::launcher::Control;
using re::launcher::join_path;
using re::launcher::Kind;
using re::launcher::Severity;

std::string full_path(const std::string& path) {
#ifdef _WIN32
    wchar_t buf[MAX_PATH] = {};
    const DWORD n = GetFullPathNameW(setup::to_fs(path).c_str(), MAX_PATH, buf, nullptr);
    return n > 0 && n < MAX_PATH ? setup::from_fs(buf) : path;
#else
    char buf[PATH_MAX] = {};
    return realpath(path.c_str(), buf) ? buf : path;
#endif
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
    re::launcher::Info info{kAppId, "Sacred Gold", RESACRED_VERSION, "SACRED", {"re-sacredgold", "sacred"}};
    info.log_file = "sacred.log";
    return info;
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
    ui::decode_png(sacred_lettering, sacred_lettering_size, &t.lettering);
    ui::decode_png(sacred_spine, sacred_spine_size, &t.spine);
    ui::decode_png(sacred_icon, sacred_icon_size, &t.icon);
    t.name = "Sacred Gold";
    t.version = std::string("Launcher " RESACRED_VERSION ", engine ") + kEngineVersion;
    t.folder_hint = "The folder with Sacred.exe and the PAK and World subfolders.";
    return t;
}

std::string ini_value(const UiSettings& settings, const std::string& key) {
    if (key == "resolution") return std::to_string(settings.width) + "x" + std::to_string(settings.height);
    for (const auto& line : settings_values(settings))
        if (line.first == key) return line.second;
    return std::string();
}

std::string View::key_name(const ui::KeyInput& input) const {
    return sacred::key_name(input.code);
}

// Inside a macOS app the ini files lie where the engine reads them, not beside the launcher in the bundle.
std::string Launcher::ini_path(const re::launcher::IniSpec& spec) const {
    const std::string data = program_directory_for(dir());
    return data == dir() ? re::launcher::Launcher::ini_path(spec) : re::data_file(info.id, data, spec.file);
}

std::vector<std::string> Launcher::folder_candidates() {
    return {re::launcher::setup_entry("re-sacredgold", "SacredDir"), re::launcher::gog_path("1207658688"),
            program_directory_for(dir()),
            full_path(join_path(dir(), "../game"))};  // development: .local/bin beside .local/game
}

re::launcher::FolderState Launcher::check_folder(const std::string& folder) {
    if (folder.empty()) return {false, Severity::Error, tr("Choose the folder where Sacred Gold is installed.")};
    re::launcher::FolderState state = re::launcher::Launcher::check_folder(folder);  // exists, readable by the engine
    if (!state.ok) return state;
    const setup::GameCheck check = setup::check_game_dir(setup::to_fs(folder));
    if (check.state == setup::GameState::Missing)
        return {false, Severity::Error,
                tr("No Sacred Gold installation in this folder (%1 is missing).", {setup::from_fs(check.missing)})};
    if (check.state != setup::GameState::Known)
        return {true, Severity::Warning,
                tr("Sacred Gold found, but this version is unknown (tested with GOG 2.28). It may not work.")};
    return {true, Severity::Ok, tr("Sacred Gold found (%1).", {setup::from_fs(check.version)})};
}

// sacred.ini is read and written by the engine's rules: the last line wins, section lines and refused values count not.
std::optional<std::string> Launcher::read_value(const Control& control, const re::launcher::IniFile& ini,
                                                const re::launcher::IniRef& ref) {
    if (ref.ini != "game") {
        std::optional<std::string> value = re::launcher::Launcher::read_value(control, ini, ref);
        if (value && control.id == "script" && !value->empty() && value->front() == '@') value->erase(0, 1);
        return value;
    }
    const std::string text = ini.text();
    if (!settings_ini(text).get("", ref.key)) return std::nullopt;
    return ini_value(parse_settings(text), ref.key);
}

bool Launcher::write_value(const Control& control, re::launcher::IniFile& ini, const std::string& ini_id) {
    if (ini_id != "game") return re::launcher::Launcher::write_value(control, ini, ini_id);
    Control c = control;
    if (c.id == "loot_hide_types") c.value = without_spaces(c.value);
    if (c.kind == Kind::Keys && c.value.empty()) c.value = "none";  // an empty value would give the default key
    re::IniFile engine = settings_ini(ini.text());
    if (!re::launcher::Launcher::write_value(c, engine, ini_id)) return false;
    ini.parse(settings_ini_text(engine));
    return true;
}

bool Launcher::launcher_switch(const std::string& name, const std::function<std::string()>& next) {
    if (name != "-mods") return false;
    mods_switch_ = next();
    return true;
}

static KeyLayout chosen_layout(const re::launcher::Model& model) {
    return model.value("key_layout") == kKeyLayoutNames[1] ? KeyLayout::Original : KeyLayout::Modern;
}

// Another layout moves the keys the player has not chosen, as the menu of the engine does.
void Launcher::changed(const std::string& id) {
    if (id.empty()) key_layout_ = chosen_layout(model);  // loaded or reset: layout and keys belong together
    if (id != "key_layout") return;
    std::string text;
    for (const Control& c : model.controls())
        if (c.kind == Kind::Keys) text += c.id + " = " + (c.value.empty() ? "none" : c.value) + "\n";
    const UiSettings now = parse_settings(text + "loot_key = " + model.value("loot_key") + "\n");
    const KeyLayout layout = chosen_layout(model);
    const KeyBinds keys = keys_in_layout(now.keys, key_layout_, layout, now.loot_key);
    key_layout_ = layout;
    for (size_t i = 0; i < kKeyActionCount; ++i) {
        model.set(kKeyActions[i].id, key_name(keys.vk[i][0]));
        model.set(kKeyActions[i].id2, key_name(keys.vk[i][1]));
    }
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

std::vector<std::string> Launcher::arguments() {
    std::vector<std::string> out{"-data", folder(), "-mods", mods.dir()};
    std::vector<std::string> rest = model.arguments();
    const auto tp = std::find(rest.begin(), rest.end(), "-tp");
    if (tp != rest.end() && tp + 1 != rest.end()) *(tp + 1) = without_spaces(*(tp + 1));
    out.insert(out.end(), rest.begin(), rest.end());
    return out;
}

// The engine's own rules decide who wins: textures, tables, texts and files of its mod set, NetScript functions of the
// same name, and mods it skips because of "requires" or "incompatible" (a note without a loser).
std::vector<re::launcher::ModConflict> Launcher::mod_conflicts() {
    std::vector<std::string> lines;
    std::string key = folder() + "|" + mods.dir();
    for (const re::launcher::Mod& m : mods.list()) {
        if (!m.enabled || !m.exists) continue;
        key += "|" + m.folder;
        lines.push_back(m.folder);
    }
    // ponytail: cached by folder names, the view asks on every frame; "Refresh" reads changed files again
    if (key == conflict_key_) return conflicts_;
    conflict_key_ = key;
    conflicts_.clear();
    if (lines.empty()) return conflicts_;
    const auto set = ModSet::load_lines(folder(), mods.dir(), lines, "launcher");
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
