#include "assets/vfs.h"

#include <cstdio>
#include <memory>
#include <stdexcept>

#include "core/file.h"
#include "core/log.h"
#include "mods/mod_set.h"

namespace sacred {
namespace {

std::string native(std::string p) {
    for (char& c : p)
        if (c == '/') c = '\\';
    return p;
}

}  // namespace

Vfs::Vfs(const std::string& game_dir, const std::string& mods_dir, bool original_mode)
    : game_dir_(game_dir),
      original_mode_(original_mode),
      mods_(original_mode ? ModSet::load_lines(game_dir, mods_dir, {}, "") : ModSet::load(game_dir, mods_dir)) {
    if (original_mode) log_line("Mods: aus im Original-Modus");
    roots_ = mods_->roots();
    roots_.push_back(game_dir);
    // Die Leser der Archive holen sich Ersatz für einzelne Einträge über active_mods() (mods/mod_set.h).
    set_active_mods(mods_);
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
