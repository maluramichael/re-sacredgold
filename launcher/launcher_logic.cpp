#include "launcher_logic.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <exception>
#include <map>
#include <memory>

#include "core/file.h"
#include "mods/mod_set.h"
#include "script/assembler.h"
#include "zip.h"

namespace sacred::launcher {
namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> out;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        out.push_back(text.substr(pos, nl - pos));
        pos = nl + 1;
    }
    return out;
}

std::string read_text(const std::string& path) {
    const std::vector<uint8_t> raw = read_file(path);
    size_t start = 0;
    if (raw.size() >= 3 && raw[0] == 0xEF && raw[1] == 0xBB && raw[2] == 0xBF) start = 3;
    return std::string(raw.begin() + std::ptrdiff_t(start), raw.end());
}

bool write_text(const std::string& path, const std::string& text) {
    try {
        write_file(path, std::vector<uint8_t>(text.begin(), text.end()));
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

LauncherMod make_mod(const std::string& folder, const std::string& dir, bool active) {
    const ModInfo info = read_mod_info(folder, dir);
    LauncherMod m;
    m.folder = folder;
    m.dir = dir;
    m.active = active;
    m.exists = directory_exists(dir);
    m.has_ini = info.has_ini;
    m.name = info.name;
    m.version = info.version;
    m.author = info.author;
    m.description = info.description;
    m.min_engine = info.min_engine;
    m.script = info.script;
    m.api = info.api;
    return m;
}

std::wstring widen(const std::string& s, UINT cp) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(cp, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(cp, 0, s.data(), int(s.size()), &w[0], n);
    return w;
}

// UTF-8 -> Codepage des Systems (die Engine öffnet Pfade mit den A-Funktionen). false, wenn ein Zeichen fehlt.
bool utf8_to_ansi(const std::string& s, std::string* out) {
    const std::wstring w = widen(s, CP_UTF8);
    if (w.empty()) {
        out->clear();
        return s.empty();
    }
    BOOL lossy = FALSE;
    const int n =
        WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, w.data(), int(w.size()), nullptr, 0, nullptr, &lossy);
    std::string a(size_t(n), '\0');
    WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, w.data(), int(w.size()), &a[0], n, nullptr, &lossy);
    *out = a;
    return !lossy;
}

bool make_dirs_w(const std::wstring& dir) {
    if (dir.empty()) return false;
    if (GetFileAttributesW(dir.c_str()) != INVALID_FILE_ATTRIBUTES) return true;
    const size_t cut = dir.find_last_of(L"\\/");
    if (cut != std::wstring::npos && cut > 2) make_dirs_w(dir.substr(0, cut));
    return CreateDirectoryW(dir.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
}

bool write_file_w(const std::wstring& path, const std::vector<uint8_t>& data) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const bool ok =
        data.empty() || (WriteFile(f, data.data(), DWORD(data.size()), &written, nullptr) && written == data.size());
    CloseHandle(f);
    return ok;
}

}  // namespace

bool LauncherMod::too_new() const {
    return (!min_engine.empty() && compare_versions(min_engine, kEngineVersion) > 0) || api_too_new();
}

bool LauncherMod::api_too_new() const {
    return re::script_status(script, api, kLuaApiVersion) == re::ScriptStatus::ApiTooNew;
}

std::string LauncherMod::script_problem() const {
    return re::script_status_text(re::script_status(script, api, kLuaApiVersion), api, kLuaApiVersion);
}

std::vector<LauncherMod> scan_mods(const std::string& mods_dir) {
    std::vector<LauncherMod> out;
    if (mods_dir.empty() || !directory_exists(mods_dir)) return out;
    auto listed = [&out](const std::string& dir) {
        for (const LauncherMod& m : out)
            if (lower(m.dir) == lower(dir)) return true;
        return false;
    };
    const std::string order = path_join(mods_dir, "load_order.txt");
    if (file_exists(order)) {
        std::vector<std::string> lines;
        try {
            lines = split_lines(read_text(order));
            // NOLINTNEXTLINE(bugprone-empty-catch): unlesbare Datei gilt als leer
        } catch (const std::exception&) {
        }
        for (const std::string& raw : lines) {
            std::string line = trim(raw);
            if (line.empty()) continue;
            bool active = true;
            if (line[0] == '#') {
                // Ausgeschalteter Mod nur, wenn hinter dem '#' genau ein vorhandener Ordner steht.
                line = trim(line.substr(1));
                if (line.empty() || !directory_exists(mod_folder_path(mods_dir, line))) continue;
                active = false;
            }
            const std::string dir = mod_folder_path(mods_dir, line);
            if (listed(dir)) continue;
            out.push_back(make_mod(line, dir, active));
        }
    }
    // Übrige Unterordner, nach Namen sortiert.
    std::vector<std::string> extra;
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(path_join(mods_dir, "*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const std::string name = fd.cFileName;
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || name.empty() || name[0] == '.') continue;
            extra.push_back(name);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    std::sort(extra.begin(), extra.end(),
              // NOLINTNEXTLINE(clang-analyzer-cplusplus.Move): kein Verschieben, Fehlalarm im Vergleich
              [](const std::string& a, const std::string& b) { return lower(a) < lower(b); });
    for (const std::string& name : extra) {
        const std::string dir = path_join(mods_dir, name);
        if (!listed(dir)) out.push_back(make_mod(name, dir, false));
    }
    return out;
}

std::string format_load_order(const std::vector<LauncherMod>& mods) {
    std::string text =
        "# re-sacredgold load order, written by the launcher. One mod folder per line, the top line wins.\n"
        "# The engine skips lines starting with '#'; \"# <folder>\" is a mod that is switched off in the launcher.\n";
    for (const LauncherMod& m : mods) {
        if (m.active)
            text += m.folder + "\n";
        else if (m.exists)
            text += "# " + m.folder + "\n";
    }
    return text;
}

bool save_load_order(const std::string& mods_dir, const std::vector<LauncherMod>& mods, std::string* error) {
    if (!directory_exists(mods_dir) && !CreateDirectoryA(mods_dir.c_str(), nullptr)) {
        if (error) *error = "Could not create " + mods_dir;
        return false;
    }
    const std::string path = path_join(mods_dir, "load_order.txt");
    if (!write_text(path, format_load_order(mods))) {
        if (error) *error = "Could not write " + path;
        return false;
    }
    return true;
}

size_t move_mod(std::vector<LauncherMod>& mods, size_t index, int delta) {
    if (index >= mods.size()) return index;
    const long long to = (long long)index + delta;
    if (to < 0 || to >= (long long)mods.size()) return index;
    std::swap(mods[index], mods[size_t(to)]);
    return size_t(to);
}

std::vector<std::string> dependency_problems(const std::string& game_dir, const std::string& mods_dir,
                                             const std::vector<LauncherMod>& mods) {
    std::vector<std::string> lines, out;
    for (const LauncherMod& m : mods)
        if (m.active && m.exists) lines.push_back(m.folder);
    if (lines.empty()) return out;
    for (const ModProblem& p : ModSet::load_lines(game_dir, mods_dir, lines, "launcher")->problems())
        out.push_back("\"" + p.mod +
                      (p.clash ? "\" is incompatible with \"" + p.other + "\"" : "\" requires " + p.other) +
                      " and will be skipped.");
    return out;
}

std::vector<LauncherConflict> find_conflicts(const std::string& game_dir, const std::string& mods_dir,
                                             const std::vector<LauncherMod>& mods) {
    std::vector<std::string> lines;
    for (const LauncherMod& m : mods)
        if (m.active && m.exists) lines.push_back(m.folder);
    std::vector<LauncherConflict> out;
    if (lines.empty()) return out;
    const std::shared_ptr<const ModSet> set = ModSet::load_lines(game_dir, mods_dir, lines, "launcher");
    const std::vector<ModInfo>& infos = set->mods();
    for (const ModConflict& c : set->conflict_list())
        out.push_back({c.what, infos[size_t(c.winner)].name, infos[size_t(c.loser)].name});
    // NetScript: gleichnamige Funktionen aus verschiedenen Mods. Die Dateien kommen unwichtigster Mod zuerst, eine
    // spätere Datei eines anderen Mods gewinnt (wie apply_mod_scripts in script/script_tree.cpp).
    for (const std::string& dir : set->script_dirs()) {
        std::map<std::string, int> owner;
        for (const ModFile& file : set->script_files(dir)) {
            script::AsmResult r;
            try {
                const std::vector<uint8_t> raw = read_file(file.path);
                r = script::assemble(std::string(raw.begin(), raw.end()));
            } catch (const std::exception&) {
                continue;
            }
            for (const script::AsmFunction& f : r.functions) {
                if (!f.ok) continue;
                const std::string key = lower(f.name);
                auto it = owner.find(key);
                if (it != owner.end() && it->second != file.mod)
                    out.push_back({"netscript " + dir + ": " + f.name, infos[size_t(file.mod)].name,
                                   infos[size_t(it->second)].name});
                owner[key] = file.mod;
            }
        }
    }
    return out;
}

InstallResult install_mod_zip(const std::string& zip_path, const std::string& mods_dir, bool overwrite) {
    InstallResult res;
    try {
        ZipReader zip(zip_path);
        struct Item {
            const ZipEntry* entry;
            std::string path;  // bereinigt, UTF-8
        };
        std::vector<Item> items;
        for (const ZipEntry& e : zip.entries()) {
            std::string clean;
            if (!safe_zip_path(e.name, &clean)) {
                res.error = "Unsafe path in the archive: \"" + e.name + "\". Nothing was installed.";
                return res;
            }
            if (e.directory || e.symlink) continue;
            if (lower(clean).compare(0, 9, "__macosx/") == 0) continue;
            items.push_back({&e, clean});
        }
        if (items.empty()) {
            res.error = "The archive contains no files.";
            return res;
        }
        // Gemeinsamer oberster Ordner?
        std::string top;
        bool common = true;
        for (const Item& it : items) {
            const size_t s = it.path.find('/');
            if (s == std::string::npos) {
                common = false;
                break;
            }
            const std::string t = it.path.substr(0, s);
            if (top.empty())
                top = t;
            else if (lower(t) != lower(top))
                common = false;
        }
        std::string folder8;
        if (common && !top.empty()) {
            folder8 = top;
            for (Item& it : items) it.path = it.path.substr(top.size() + 1);
        } else {
            std::string base = zip_path;
            const size_t cut = base.find_last_of("\\/");
            if (cut != std::string::npos) base = base.substr(cut + 1);
            const size_t dot = base.find_last_of('.');
            if (dot != std::string::npos && dot > 0) base = base.substr(0, dot);
            // Der Name der .zip ist ANSI, für die Prüfung und die W-Funktionen nach UTF-8.
            const std::wstring w = widen(base, CP_ACP);
            const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
            folder8.assign(size_t(n), '\0');
            if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), &folder8[0], n, nullptr, nullptr);
            std::string clean;
            if (!safe_zip_path(folder8, &clean) || clean.find('/') != std::string::npos) {
                res.error = "The archive name \"" + base + "\" cannot be used as a folder name.";
                return res;
            }
            folder8 = clean;
        }
        if (lower(folder8) == "load_order.txt" || !utf8_to_ansi(folder8, &res.folder)) {
            res.error = "The mod folder name \"" + folder8 + "\" cannot be used on this system.";
            return res;
        }
        const std::wstring target = widen(mods_dir, CP_ACP) + L"\\" + widen(folder8, CP_UTF8);
        if (GetFileAttributesW(target.c_str()) != INVALID_FILE_ATTRIBUTES && !overwrite) {
            res.exists = true;
            res.error = "The mod folder \"" + res.folder + "\" already exists.";
            return res;
        }
        // Erst alles prüfen (entpacken, Größe, CRC-32), dann schreiben: ein kaputtes Archiv hinterlässt nichts.
        for (const Item& it : items) zip.read(*it.entry);
        if (!make_dirs_w(target)) {
            res.error = "Could not create the mod folder " + res.folder + ".";
            return res;
        }
        for (const Item& it : items) {
            std::wstring rel = widen(it.path, CP_UTF8);
            for (wchar_t& c : rel)
                if (c == L'/') c = L'\\';
            const std::wstring full = target + L"\\" + rel;
            const size_t cut = full.find_last_of(L'\\');
            make_dirs_w(full.substr(0, cut));
            if (!write_file_w(full, zip.read(*it.entry))) {
                res.error = "Could not write " + it.path + ".";
                return res;
            }
            ++res.files;
        }
        res.ok = true;
    } catch (const std::exception& e) {
        res.error = std::string("Not a usable ZIP archive: ") + e.what();
    }
    return res;
}

size_t add_installed(std::vector<LauncherMod>& mods, const std::string& mods_dir, const std::string& folder) {
    const std::string dir = mod_folder_path(mods_dir, folder);
    for (size_t i = 0; i < mods.size(); ++i) {
        if (lower(mods[i].dir) == lower(dir)) {
            mods[i] = make_mod(mods[i].folder, dir, true);
            return i;
        }
    }
    size_t pos = 0;
    for (size_t i = 0; i < mods.size(); ++i)
        if (mods[i].active) pos = i + 1;
    mods.insert(mods.begin() + std::ptrdiff_t(pos), make_mod(folder, dir, true));
    return pos;
}

LauncherConfig parse_launcher_config(const std::string& text) {
    LauncherConfig c;
    const std::map<std::string, std::string> kv = parse_mod_ini(text);
    auto it = kv.find("game_dir");
    if (it != kv.end()) c.game_dir = it->second;
    it = kv.find("close_on_play");
    if (it != kv.end()) c.close_on_play = it->second != "0";
    it = kv.find("args");
    if (it != kv.end()) c.args = it->second;
    it = kv.find("mods_dir");
    if (it != kv.end()) c.mods_dir = it->second;
    for (const auto& entry : kv)
        if (entry.first.compare(0, 7, "switch.") == 0 && !entry.second.empty())
            c.switches["-" + entry.first.substr(7)] = entry.second;
    return c;
}

std::string format_launcher_config(const LauncherConfig& c) {
    // parse_mod_ini nimmt ein Paar Anführungszeichen um den ganzen Wert weg: dann eines zusätzlich schreiben.
    auto kept = [](const std::string& v) {
        return v.size() >= 2 && v.front() == '"' && v.back() == '"' ? "\"" + v + "\"" : v;
    };
    std::string text =
        "# re-sacredgold launcher settings\n"
        "game_dir = " +
        kept(c.game_dir) +
        "\n"
        "close_on_play = " +
        std::string(c.close_on_play ? "1" : "0") +
        "\n"
        "mods_dir = " +
        kept(c.mods_dir) +
        "\n"
        "args = " +
        kept(c.args) + "\n";
    for (const auto& s : c.switches)
        if (s.first.size() > 1 && !s.second.empty())
            text += "switch." + s.first.substr(1) + " = " + kept(s.second) + "\n";
    return text;
}

bool load_launcher_config(const std::string& path, LauncherConfig* out) {
    if (!file_exists(path)) return false;
    try {
        *out = parse_launcher_config(read_text(path));
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

bool save_launcher_config(const std::string& path, const LauncherConfig& c) {
    return write_text(path, format_launcher_config(c));
}

bool parse_resolution(const std::string& text, int* width, int* height) {
    const std::string s = trim(text);
    size_t i = 0;
    auto number = [&s, &i](int* v) {
        const size_t start = i;
        long n = 0;
        while (i < s.size() && s[i] >= '0' && s[i] <= '9' && i - start < 6) n = n * 10 + (s[i++] - '0');
        *v = int(n);
        return i > start;
    };
    auto spaces = [&s, &i]() {
        while (i < s.size() && s[i] == ' ') ++i;
    };
    int w = 0, h = 0;
    if (!number(&w)) return false;
    spaces();
    if (i >= s.size() || (s[i] != 'x' && s[i] != 'X' && s[i] != '*')) return false;
    ++i;
    spaces();
    if (!number(&h) || i != s.size()) return false;
    if (w < 320 || h < 240 || w > 16384 || h > 16384) return false;
    *width = w;
    *height = h;
    return true;
}

std::string engine_arguments(const std::string& game_dir, const std::string& mods_dir, const std::string& extra) {
    auto quoted = [](std::string p) {
        if (!p.empty() && (p.back() == '\\' || p.back() == '/')) p += '.';
        return "\"" + p + "\"";
    };
    std::string a = "-data " + quoted(game_dir) + " -mods " + quoted(mods_dir);
    const std::string e = trim(extra);
    if (!e.empty()) a += " " + e;
    return a;
}

std::vector<TryPreset> parse_try_list(const std::string& text) {
    std::vector<TryPreset> out;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        const std::string line = trim(text.substr(pos, end - pos));
        pos = end + 1;
        if (line.empty() || line[0] == '#') continue;
        std::string part[4];
        size_t from = 0;
        for (int i = 0; i < 4 && from <= line.size(); ++i) {
            size_t bar = line.find('|', from);
            if (bar == std::string::npos || i == 3) bar = line.size();
            part[i] = trim(line.substr(from, bar - from));
            from = bar + 1;
        }
        if (!part[0].empty() && !part[1].empty()) out.push_back(TryPreset{part[0], part[1], part[2], part[3]});
    }
    return out;
}

std::string try_arguments(const TryPreset& p) {
    std::string script =
        "await movie; +700:skip; await game; +1500:key enter; +900:key enter; +900:key enter; +900:key enter";
    if (!p.script.empty()) script += "; " + p.script;
    // Eine Zeile mit eigenem -class gewinnt (das erste -class der Kommandozeile zählt).
    std::string a = (p.args.find("-class ") != std::string::npos ? "" : "-class 1 ") +
                    std::string("-skipintro -script \"" + script + "\" -script-input -realtime");
    if (!p.args.empty()) a += " " + p.args;
    return a;
}

}  // namespace sacred::launcher
