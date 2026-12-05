#include "assets/vfs.h"

#include <cstdio>
#include <memory>
#include <stdexcept>

#include "core/file.h"

namespace sacred {
namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

std::string native(std::string p) {
    for (char& c : p)
        if (c == '/') c = '\\';
    return p;
}

}  // namespace

Vfs::Vfs(const std::string& game_dir, const std::string& mods_dir) : game_dir_(game_dir) {
    if (!mods_dir.empty()) {
        const std::string order = path_join(mods_dir, "load_order.txt");
        if (file_exists(order)) {
            std::vector<uint8_t> raw = read_file(order);
            std::string text(raw.begin(), raw.end());
            size_t pos = 0;
            while (pos <= text.size()) {
                size_t nl = text.find('\n', pos);
                if (nl == std::string::npos) nl = text.size();
                std::string line = trim(text.substr(pos, nl - pos));
                pos = nl + 1;
                if (line.empty() || line[0] == '#') continue;
                const std::string dir = path_join(mods_dir, native(line));
                if (directory_exists(dir)) roots_.push_back(dir);
            }
        }
    }
    roots_.push_back(game_dir);
}

std::string Vfs::find(const std::string& rel) const {
    const std::string r = native(rel);
    for (const std::string& root : roots_) {
        const std::string p = path_join(root, r);
        if (file_exists(p)) return p;
    }
    return {};
}

std::string Vfs::require(const std::string& rel) const {
    std::string p = find(rel);
    if (p.empty()) throw std::runtime_error("Spieldatei fehlt: " + rel + " (Spielverzeichnis " + game_dir_ + ")");
    return p;
}

std::vector<std::string> Vfs::find_all(const std::string& rel) const {
    std::vector<std::string> out;
    const std::string r = native(rel);
    for (const std::string& root : roots_) {
        const std::string p = path_join(root, r);
        if (file_exists(p)) out.push_back(p);
    }
    return out;
}

bool looks_like_game_dir(const std::string& dir) {
    return file_exists(path_join(dir, "PAK\\texture.pak")) && file_exists(path_join(dir, "World\\sectors.wldx"));
}

}  // namespace sacred
