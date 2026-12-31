#include "mods/mod_set.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <exception>

#include "core/file.h"
#include "core/log.h"
#include "re/lock.h"
#include "re/os.h"

namespace sacred {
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

std::string upper(std::string s) {
    for (char& c : s)
        if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    return s;
}

// Text of a hand-written file: bytes that are no valid UTF-8 are read in the code page of the system (Windows),
// elsewhere they stay as they are.
std::string utf8_or_ansi(const std::string& text) {
#ifdef _WIN32
    if (!text.empty() && !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), int(text.size()), nullptr, 0))
        return re::from_ansi(text);
#endif
    return text;
}

std::string native(const std::string& p) {
    return re::native_path(p);
}

std::string slashes(std::string p) {
    for (char& c : p)
        if (c == '\\') c = '/';
    return p;
}

// Ganzer Text einer Datei ohne UTF-8-BOM.
std::string read_text(const std::string& path) {
    const std::vector<uint8_t> raw = read_file(path);
    size_t start = 0;
    if (raw.size() >= 3 && raw[0] == 0xEF && raw[1] == 0xBB && raw[2] == 0xBF) start = 3;
    return std::string(raw.begin() + std::ptrdiff_t(start), raw.end());
}

std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> out;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::string line = text.substr(pos, nl - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        out.push_back(line);
        pos = nl + 1;
    }
    return out;
}

// Alle Dateien unter dir, Pfade relativ mit '/', rekursiv.
void list_files(const std::string& dir, const std::string& rel, std::vector<std::pair<std::string, std::string>>& out) {
    const std::string prefix = rel.empty() ? rel : rel + "/";
    for (const std::string& name : re::list_dir(re::native_path(dir), kOnlyFiles))
        out.emplace_back(prefix + name, path_join(dir, name));
    for (const std::string& name : re::list_dir(re::native_path(dir), kOnlyFolders))
        list_files(path_join(dir, name), prefix + name, out);
}

bool is_absolute(const std::string& p) {
    // Laufwerk (C:), UNC-Pfad (\\\\Rechner) oder POSIX-Wurzel (/pfad).
    return (p.size() >= 2 && p[1] == ':') || (!p.empty() && p[0] == '/') ||
           (p.size() >= 2 && p[0] == '\\' && p[1] == '\\');
}

// "textures/foo.png" -> ("textures", "foo.png")
void split_first(const std::string& rel, std::string* first, std::string* rest) {
    const size_t s = rel.find('/');
    *first = s == std::string::npos ? std::string() : rel.substr(0, s);
    *rest = s == std::string::npos ? rel : rel.substr(s + 1);
}

std::string stem_of(const std::string& name) {
    const size_t dot = name.find_last_of('.');
    return dot == std::string::npos ? name : name.substr(0, dot);
}

std::string ext_of(const std::string& name) {
    const size_t dot = name.find_last_of('.');
    return dot == std::string::npos ? std::string() : lower(name.substr(dot + 1));
}

// Escapes in Texten: \n, \t, \\.
std::string unescape(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            const char n = s[i + 1];
            if (n == 'n') {
                out += '\n';
                ++i;
                continue;
            }
            if (n == 't') {
                out += '\t';
                ++i;
                continue;
            }
            if (n == '\\') {
                out += '\\';
                ++i;
                continue;
            }
        }
        out += s[i];
    }
    return out;
}

// Sperre für den aktiven Zeiger, angelegt vor main (statische Initialisierung im Hauptfaden).
re::Lock g_lock;
std::shared_ptr<const ModSet> g_active;
const std::shared_ptr<const ModSet> g_empty = std::make_shared<ModSet>();

}  // namespace

int compare_versions(const std::string& a, const std::string& b) {
    // Zahlen zwischen den Punkten einzeln vergleichen, fehlende Teile zählen 0; ab der ersten Nicht-Ziffer
    // außer '.' ist Schluss ("1.2-beta" == "1.2").
    auto parts = [](const std::string& s) {
        std::vector<long> out;
        long v = 0;
        bool any = false;
        for (const char c : s) {
            if (c >= '0' && c <= '9') {
                v = v * 10 + (c - '0');
                any = true;
            } else if (c == '.') {
                out.push_back(v);
                v = 0;
                any = false;
            } else {
                break;
            }
        }
        if (any || out.empty()) out.push_back(v);
        return out;
    };
    const std::vector<long> x = parts(a), y = parts(b);
    for (size_t i = 0; i < x.size() || i < y.size(); ++i) {
        const long u = i < x.size() ? x[i] : 0, w = i < y.size() ? y[i] : 0;
        if (u != w) return u < w ? -1 : 1;
    }
    return 0;
}

std::map<std::string, std::string> parse_mod_ini(const std::string& text) {
    std::map<std::string, std::string> out;
    for (const std::string& raw : split_lines(text)) {
        const std::string line = trim(raw);
        if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = lower(trim(line.substr(0, eq)));
        std::string value = trim(line.substr(eq + 1));
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = value.substr(1, value.size() - 2);
        if (!key.empty() && out.find(key) == out.end()) out[key] = value;
    }
    return out;
}

std::vector<std::pair<std::string, std::string>> parse_mod_texts(const std::string& text,
                                                                 std::vector<std::string>* errors) {
    std::vector<std::pair<std::string, std::string>> out;
    const bool bom =
        text.size() >= 3 && uint8_t(text[0]) == 0xEF && uint8_t(text[1]) == 0xBB && uint8_t(text[2]) == 0xBF;
    const std::vector<std::string> lines = split_lines(bom ? text.substr(3) : text);
    for (size_t n = 0; n < lines.size(); ++n) {
        const std::string line = trim(lines[n]);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos || eq == 0) {
            if (errors) errors->push_back("Zeile " + std::to_string(n + 1) + ": kein \"schlüssel=text\"");
            continue;
        }
        out.emplace_back(trim(line.substr(0, eq)), unescape(trim(line.substr(eq + 1))));
    }
    return out;
}

std::vector<std::vector<std::string>> parse_csv(const std::string& text) {
    std::vector<std::vector<std::string>> rows;
    char sep = 0;
    size_t i = 0;
    const size_t n = text.size();
    while (i < n) {
        // Zeile überspringen, wenn leer oder Kommentar.
        size_t line_end = text.find('\n', i);
        if (line_end == std::string::npos) line_end = n;
        const std::string probe = trim(text.substr(i, line_end - i));
        if (probe.empty() || probe[0] == '#') {
            i = line_end + 1;
            continue;
        }
        if (!sep) {
            size_t commas = 0, semis = 0;
            for (const char c : probe) {
                if (c == ',') ++commas;
                if (c == ';') ++semis;
            }
            sep = semis > commas ? ';' : ',';
        }
        std::vector<std::string> row;
        std::string cell;
        bool quoted = false, done = false;
        while (i < n && !done) {
            const char c = text[i];
            if (quoted) {
                if (c == '"') {
                    if (i + 1 < n && text[i + 1] == '"') {
                        cell += '"';
                        i += 2;
                        continue;
                    }
                    quoted = false;
                } else {
                    cell += c;
                }
                ++i;
                continue;
            }
            if (c == '"') {
                quoted = true;
            } else if (c == sep) {
                row.push_back(trim(cell));
                cell.clear();
            } else if (c == '\n') {
                done = true;
            } else if (c != '\r') {
                cell += c;
            }
            ++i;
        }
        row.push_back(trim(cell));
        rows.push_back(row);
    }
    return rows;
}

bool parse_mod_int(const std::string& s0, int64_t* out) {
    const std::string s = trim(s0);
    if (s.empty()) return false;
    char* end = nullptr;
    const bool hex = s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
    const long long v =
        hex ? static_cast<long long>(std::strtoull(s.c_str() + 2, &end, 16)) : std::strtoll(s.c_str(), &end, 10);
    if (!end || *end != 0 || (hex && s.size() == 2)) return false;
    *out = v;
    return true;
}

void ModSet::add_conflict(const std::string& what, int winner, int loser) {
    const std::string line =
        what + ": \"" + mods_[size_t(winner)].name + "\" gewinnt vor \"" + mods_[size_t(loser)].name + "\"";
    conflicts_.push_back(line);
    conflict_list_.push_back({what, winner, loser});
}

std::string mod_folder_path(const std::string& mods_dir, const std::string& line) {
    return is_absolute(line) ? native(line) : path_join(mods_dir, native(line));
}

namespace {

// Ordnername eines Mods in Kleinbuchstaben: so nennen ihn requires und incompatible.
std::string mod_id(const ModInfo& m) {
    const std::string f = slashes(m.folder);
    return lower(f.substr(f.find_last_of('/') + 1));
}

// "a>=1.2, b" als Paare aus Kennung und Mindestversion.
std::vector<std::pair<std::string, std::string>> parse_mod_list(const std::string& s) {
    std::vector<std::pair<std::string, std::string>> out;
    for (size_t from = 0; from <= s.size();) {
        const size_t comma = (std::min)(s.find(',', from), s.size());
        const std::string item = s.substr(from, comma - from);
        const size_t ge = item.find(">=");
        const std::string id = lower(trim(item.substr(0, ge)));
        if (!id.empty()) out.emplace_back(id, ge == std::string::npos ? std::string() : trim(item.substr(ge + 2)));
        from = comma + 1;
    }
    return out;
}

bool clashes_with(const ModInfo& a, const ModInfo& b) {
    for (const auto& c : parse_mod_list(a.clashes))
        if (c.first == mod_id(b)) return true;
    return false;
}

// Erste unerfüllte Voraussetzung, leer: alle da.
std::string missing_need(const ModInfo& m, const std::vector<ModInfo>& mods) {
    for (const auto& need : parse_mod_list(m.needs)) {
        const bool there = std::any_of(mods.begin(), mods.end(), [&need](const ModInfo& o) {
            return mod_id(o) == need.first && (need.second.empty() || compare_versions(o.version, need.second) >= 0);
        });
        if (!there) return need.second.empty() ? need.first : need.first + ">=" + need.second;
    }
    return std::string();
}

// Rückt jede Voraussetzung, die über ihrem Mod steht, direkt unter ihn. Die Grenze bricht Kreise ab.
void order_by_needs(std::vector<ModInfo>& mods) {
    for (size_t pass = 0; pass < mods.size() * mods.size(); ++pass) {
        bool moved = false;
        for (size_t i = 0; i < mods.size() && !moved; ++i)
            for (const auto& need : parse_mod_list(mods[i].needs))
                for (size_t k = 0; k < i && !moved; ++k)
                    if (mod_id(mods[k]) == need.first) {
                        std::rotate(mods.begin() + k, mods.begin() + k + 1, mods.begin() + i + 1);
                        moved = true;
                    }
        if (!moved) return;
    }
}

}  // namespace

std::vector<ModProblem> resolve_dependencies(std::vector<ModInfo>& mods) {
    std::vector<ModProblem> out;
    for (size_t i = 0; i < mods.size(); ++i)
        for (size_t k = i + 1; k < mods.size();) {
            if (clashes_with(mods[i], mods[k]) || clashes_with(mods[k], mods[i])) {
                out.push_back({mods[k].name, mods[i].name, true});
                mods.erase(mods.begin() + k);
            } else {
                ++k;
            }
        }
    for (size_t i = 0; i < mods.size();) {
        const std::string need = missing_need(mods[i], mods);
        if (need.empty()) {
            ++i;
            continue;
        }
        out.push_back({mods[i].name, need, false});
        mods.erase(mods.begin() + i);
        i = 0;  // wer diesen Mod brauchte, entfällt jetzt auch
    }
    order_by_needs(mods);
    return out;
}

ModInfo read_mod_info(const std::string& folder, const std::string& dir) {
    ModInfo info;
    info.folder = folder;
    info.dir = dir;
    const size_t cut = slashes(folder).find_last_of('/');
    info.name = cut == std::string::npos ? folder : folder.substr(cut + 1);
    const std::string ini = path_join(dir, "mod.ini");
    if (!file_exists(ini)) return info;
    try {
        const std::map<std::string, std::string> kv = parse_mod_ini(utf8_or_ansi(read_text(ini)));
        info.has_ini = true;
        auto get = [&kv](const char* a, const char* b) {
            auto it = kv.find(a);
            if (it == kv.end()) it = kv.find(b);
            return it == kv.end() ? std::string() : it->second;
        };
        const std::string name = get("name", "name");
        if (!name.empty()) info.name = name;
        info.version = get("version", "version");
        info.author = get("author", "autor");
        info.description = get("description", "beschreibung");
        info.min_engine = get("min_engine", "mindestversion");
        info.needs = get("requires", "benoetigt");
        info.clashes = get("incompatible", "unvertraeglich");
        // Lua-Einstieg und Schnittstelle liest der gemeinsame Baustein (re/mod_manifest.h).
        const re::ModManifest manifest = re::ModManifest::parse(read_text(ini));
        info.script = manifest.script;
        info.api = manifest.api;
    } catch (const std::exception& e) {
        log_line("Mods: %s", e.what());
    }
    return info;
}

void ModSet::scan_mod(int index) {
    const ModInfo& mod = mods_[size_t(index)];
    std::vector<std::pair<std::string, std::string>> files;
    list_files(mod.dir, "", files);
    std::sort(files.begin(), files.end());
    for (const auto& f : files) {
        const std::string rel = lower(f.first);
        const std::string& full = f.second;
        std::string top, rest;
        split_first(rel, &top, &rest);
        if (top.empty()) {
            // Dateien direkt im Mod-Ordner: Beschreibung und Liesmich gehören zum Mod, der Rest überlagert.
            if (rel == "mod.ini" || rel.compare(0, 6, "readme") == 0 || rel.compare(0, 8, "liesmich") == 0) continue;
        }
        const bool direct = rest.find('/') == std::string::npos;
        const std::string ext = ext_of(rest);
        if (top == "textures" && direct) {
            scan_texture(index, f.first, full, ext);
            continue;
        }
        if (top == "models" && direct) {
            scan_model(index, f.first, full, ext);
            continue;
        }
        if (top == "sounds" && direct) {
            scan_sound(index, f.first, rest, full, ext);
            continue;
        }
        if (top == "text" && direct) {
            scan_text(index, f.first, rest, full, ext);
            continue;
        }
        if (top == "tables" && direct) {
            scan_table(index, f.first, rest, full, ext);
            continue;
        }
        if (top == "netscript") {
            if (ext != "nsa") continue;
            const size_t cut = rest.find_last_of('/');
            const std::string dir = cut == std::string::npos ? std::string() : rest.substr(0, cut);
            scripts_[dir].push_back({full, index});
            continue;
        }
        auto it = files_.find(rel);
        if (it == files_.end())
            files_[rel] = index;
        else if (it->second != index)
            add_conflict(f.first, it->second, index);
    }
}

void ModSet::scan_texture(int index, const std::string& shown, const std::string& full, const std::string& ext) {
    const ModInfo& mod = mods_[size_t(index)];
    if (ext != "png" && ext != "tga") {
        log_line("Mod \"%s\": %s ist kein PNG oder TGA, übergangen", mod.name.c_str(), shown.c_str());
        return;
    }
    const std::string key = upper(stem_of(shown.substr(shown.find('/') + 1)));
    auto it = textures_.find(key);
    if (it == textures_.end()) {
        textures_[key] = {full, index};
    } else if (it->second.mod == index) {
        if (ext == "png") it->second.path = full;  // PNG vor TGA im selben Mod
    } else {
        add_conflict("textures/" + key, it->second.mod, index);
    }
}

void ModSet::scan_model(int index, const std::string& shown, const std::string& full, const std::string& ext) {
    const ModInfo& mod = mods_[size_t(index)];
    if (ext != "grn") {
        log_line("Mod \"%s\": %s ist keine GRN-Datei, übergangen", mod.name.c_str(), shown.c_str());
        return;
    }
    const std::string key = upper(stem_of(shown.substr(shown.find('/') + 1)));
    auto it = models_.find(key);
    if (it == models_.end())
        models_[key] = {full, index};
    else if (it->second.mod != index)
        add_conflict("models/" + key, it->second.mod, index);
}

void ModSet::scan_sound(int index, const std::string& shown, const std::string& rest, const std::string& full,
                        const std::string& ext) {
    const ModInfo& mod = mods_[size_t(index)];
    int64_t id = 0;
    if ((ext != "wav" && ext != "mp3") || !parse_mod_int(stem_of(rest), &id) || id < 0 || id > 0xFFFFFF) {
        log_line("Mod \"%s\": %s ist nicht <nummer>.wav oder <nummer>.mp3, übergangen", mod.name.c_str(),
                 shown.c_str());
        return;
    }
    auto it = sounds_.find(uint32_t(id));
    if (it == sounds_.end())
        sounds_[uint32_t(id)] = {ModFile{full, index}, ext == "mp3"};
    else if (it->second.first.mod != index)
        add_conflict("sounds/" + std::to_string(id), it->second.first.mod, index);
}

void ModSet::scan_text(int index, const std::string& shown, const std::string& rest, const std::string& full,
                       const std::string& ext) {
    const ModInfo& mod = mods_[size_t(index)];
    if (ext != "txt") return;
    const std::string lang = stem_of(rest);
    std::vector<std::string> errors;
    std::vector<std::pair<std::string, std::string>> entries;
    try {
        entries = parse_mod_texts(read_text(full), &errors);
    } catch (const std::exception& e) {
        errors.push_back(e.what());
    }
    for (const std::string& e : errors) log_line("Mod \"%s\": %s: %s", mod.name.c_str(), shown.c_str(), e.c_str());
    std::map<std::string, ModText>& table = texts_[lang];
    for (const auto& kv : entries) {
        const std::string key = upper(kv.first);
        auto it = table.find(key);
        if (it == table.end()) {
            table[key] = {kv.first, kv.second, index};
        } else if (it->second.mod == index) {
            it->second.text = kv.second;  // im selben Mod gilt die letzte Zeile
        } else {
            add_conflict("text/" + lang + ": " + kv.first, it->second.mod, index);
        }
    }
}

void ModSet::scan_table(int index, const std::string& shown, const std::string& rest, const std::string& full,
                        const std::string& ext) {
    const ModInfo& mod = mods_[size_t(index)];
    if (ext != "csv") return;
    const std::string name = stem_of(rest);
    std::vector<std::vector<std::string>> rows;
    try {
        rows = parse_csv(read_text(full));
    } catch (const std::exception& e) {
        log_line("Mod \"%s\": %s: %s", mod.name.c_str(), shown.c_str(), e.what());
        return;
    }
    if (rows.empty()) return;
    const std::vector<std::string>& head = rows[0];
    int id_col = -1;
    for (size_t c = 0; c < head.size(); ++c)
        if (lower(head[c]) == "id") id_col = int(c);
    if (id_col < 0) {
        log_line("Mod \"%s\": %s: Spalte \"id\" fehlt, Datei übergangen", mod.name.c_str(), shown.c_str());
        return;
    }
    auto& table = tables_[name];
    for (size_t r = 1; r < rows.size(); ++r) {
        const std::vector<std::string>& row = rows[r];
        int64_t id = 0;
        if (size_t(id_col) >= row.size() || !parse_mod_int(row[size_t(id_col)], &id) || id < 0 || id > 0xFFFFFFFFll) {
            log_line("Mod \"%s\": %s Zeile %zu: keine gültige id, übergangen", mod.name.c_str(), shown.c_str(), r + 1);
            continue;
        }
        auto& cells = table[uint32_t(id)];
        for (size_t c = 0; c < row.size() && c < head.size(); ++c) {
            if (int(c) == id_col || row[c].empty() || head[c].empty()) continue;
            const std::string col = lower(head[c]);
            auto it = cells.find(col);
            if (it == cells.end())
                cells[col] = {head[c], row[c], index};
            else if (it->second.mod == index)
                it->second.value = row[c];
            else
                add_conflict("tables/" + name + " " + std::to_string(id) + "." + head[c], it->second.mod, index);
        }
    }
}

std::shared_ptr<const ModSet> ModSet::load(const std::string& game_dir, const std::string& mods_dir) {
    if (mods_dir.empty()) return load_lines(game_dir, mods_dir, {}, "");
    const std::string order = path_join(mods_dir, "load_order.txt");
    if (!file_exists(order)) return load_lines(game_dir, mods_dir, {}, "");
    std::vector<std::string> lines;
    try {
        lines = split_lines(read_text(order));
        for (std::string& line : lines) line = utf8_or_ansi(line);
    } catch (const std::exception& e) {
        log_line("Mods: %s", e.what());
        return load_lines(game_dir, mods_dir, {}, "");
    }
    return load_lines(game_dir, mods_dir, lines, order);
}

std::shared_ptr<const ModSet> ModSet::load_lines(const std::string& game_dir, const std::string& mods_dir,
                                                 const std::vector<std::string>& lines, const std::string& order) {
    auto set = std::make_shared<ModSet>();
    set->game_dir_ = game_dir;
    if (lines.empty()) return set;
    for (const std::string& raw : lines) {
        const std::string line = trim(raw);
        if (line.empty() || line[0] == '#') continue;
        const std::string dir = mod_folder_path(mods_dir, line);
        bool dup = false;
        for (const ModInfo& m : set->mods_)
            if (lower(m.dir) == lower(dir)) dup = true;
        if (dup) {
            set->skipped_.push_back(line + ": steht doppelt in load_order.txt");
            continue;
        }
        if (!re::dir_exists(re::native_path(dir))) {
            set->skipped_.push_back(line + ": Ordner fehlt");
            continue;
        }
        const ModInfo info = read_mod_info(line, dir);
        if (!info.min_engine.empty() && compare_versions(info.min_engine, kEngineVersion) > 0) {
            set->skipped_.push_back(info.name + ": braucht Engine " + info.min_engine + ", diese ist " +
                                    kEngineVersion);
            continue;
        }
        // Zu neue Lua-Schnittstelle: wie eine zu hohe Mindestversion, der Mod ist nicht ladbar (auch nicht seine
        // Daten).
        if (info.script_status() == re::ScriptStatus::ApiTooNew) {
            set->skipped_.push_back(info.name + ": " +
                                    re::script_status_text(info.script_status(), info.api, kLuaApiVersion));
            continue;
        }
        set->mods_.push_back(info);
    }
    set->problems_ = resolve_dependencies(set->mods_);
    for (const ModProblem& p : set->problems_)
        set->skipped_.push_back(p.mod + (p.clash ? ": verträgt sich nicht mit " : ": braucht ") + p.other);
    for (int i = 0; i < int(set->mods_.size()); ++i) set->scan_mod(i);

    log_line("Mods: %zu aktiv (%s), Engine %s", set->mods_.size(), order.c_str(), kEngineVersion);
    for (size_t i = 0; i < set->mods_.size(); ++i) {
        const ModInfo& m = set->mods_[i];
        log_line("  %zu. %s%s%s%s%s [%s]%s%s", i + 1, m.name.c_str(), m.version.empty() ? "" : " ", m.version.c_str(),
                 m.author.empty() ? "" : " von ", m.author.c_str(), m.folder.c_str(), m.description.empty() ? "" : ": ",
                 m.description.c_str());
    }
    for (const std::string& s : set->skipped_) log_line("Mod übersprungen: %s", s.c_str());
    if (!set->mods_.empty()) log_line("Mod-Inhalt: %s", set->describe().c_str());
    for (const std::string& c : set->conflicts_) log_line("Mod-Konflikt: %s", c.c_str());
    return set;
}

std::vector<std::string> ModSet::roots() const {
    std::vector<std::string> r;
    r.reserve(mods_.size());
    for (const ModInfo& m : mods_) r.push_back(m.dir);
    return r;
}

const ModFile* ModSet::texture(const std::string& entry_name) const {
    if (textures_.empty()) return nullptr;
    auto it = textures_.find(upper(stem_of(entry_name)));
    return it == textures_.end() ? nullptr : &it->second;
}

const ModFile* ModSet::model(const std::string& entry_name) const {
    if (models_.empty()) return nullptr;
    std::string key = upper(entry_name);
    if (key.size() >= 4 && key.compare(key.size() - 4, 4, ".GRN") == 0) key.resize(key.size() - 4);
    auto it = models_.find(key);
    return it == models_.end() ? nullptr : &it->second;
}

const ModFile* ModSet::sound(uint32_t id, bool* mp3) const {
    auto it = sounds_.find(id);
    if (it == sounds_.end()) return nullptr;
    if (mp3) *mp3 = it->second.second;
    return &it->second.first;
}

std::vector<uint32_t> ModSet::sound_ids() const {
    std::vector<uint32_t> ids;
    ids.reserve(sounds_.size());
    for (const auto& kv : sounds_) ids.push_back(kv.first);
    return ids;
}

std::vector<ModText> ModSet::texts(const std::string& language) const {
    std::vector<ModText> out;
    auto it = texts_.find(lower(language));
    if (it == texts_.end()) return out;
    for (const auto& kv : it->second) out.push_back(kv.second);
    return out;
}

std::vector<ModTableRow> ModSet::table(const std::string& name) const {
    std::vector<ModTableRow> out;
    auto it = tables_.find(lower(name));
    if (it == tables_.end()) return out;
    for (const auto& row : it->second) {
        ModTableRow r;
        r.id = row.first;
        for (const auto& cell : row.second) r.cells.push_back(cell.second);
        out.push_back(r);
    }
    return out;
}

std::vector<ModFile> ModSet::script_files(const std::string& dir) const {
    std::string d = lower(slashes(dir));
    // Volle Pfade unter dem Spielverzeichnis oder einem Mod-Ordner auf den relativen Teil kürzen.
    std::vector<std::string> bases = {lower(slashes(game_dir_))};
    for (const ModInfo& m : mods_) bases.push_back(lower(slashes(m.dir)));
    for (std::string b : bases) {
        if (b.empty()) continue;
        if (b.back() != '/') b += '/';
        if (d.compare(0, b.size(), b) == 0) {
            d = d.substr(b.size());
            break;
        }
    }
    while (!d.empty() && d.back() == '/') d.pop_back();
    auto it = scripts_.find(d);
    if (it == scripts_.end()) return {};
    std::vector<ModFile> out(it->second.rbegin(), it->second.rend());
    return out;
}

std::vector<std::string> ModSet::script_dirs() const {
    std::vector<std::string> out;
    out.reserve(scripts_.size());
    for (const auto& kv : scripts_) out.push_back(kv.first);
    return out;
}

std::string ModSet::describe() const {
    size_t texts = 0, rows = 0, scripts = 0;
    for (const auto& kv : texts_) texts += kv.second.size();
    for (const auto& kv : tables_) rows += kv.second.size();
    for (const auto& kv : scripts_) scripts += kv.second.size();
    char buf[256];
    std::snprintf(
        buf, sizeof(buf),
        "%zu Mods: %zu Texturen, %zu Modelle, %zu Töne, %zu Texte, %zu Tabellenzeilen, %zu Skriptdateien, %zu Dateien",
        mods_.size(), textures_.size(), models_.size(), sounds_.size(), texts, rows, scripts, files_.size());
    return buf;
}

std::shared_ptr<const ModSet> active_mods() {
    const re::LockGuard lock(g_lock);
    return g_active ? g_active : g_empty;
}

void set_active_mods(std::shared_ptr<const ModSet> mods) {
    const re::LockGuard lock(g_lock);
    g_active = std::move(mods);
}

}  // namespace sacred
