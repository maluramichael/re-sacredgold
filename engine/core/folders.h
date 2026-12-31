#pragma once
// Where the program keeps what it writes and where the files that came with it lie. Both are the folder of the program,
// except inside a macOS app: writing into the bundle breaks its signature (docs/macos.md).
#include <cstdlib>
#include <string>

#include "core/file.h"

namespace sacred {

inline std::string user_home() {
    const char* home = std::getenv("HOME");
    return home ? home : "";
}
// Settings, saves, log, mods and output. In an app the game data folder: the folder holding the app if the data is
// there, else ~/Games/sacred.
inline std::string program_directory_for(const std::string& exe_dir, const std::string& home = user_home()) {
    return re::program_dir_for(exe_dir, home, "sacred", "PAK/texture.pak");
}
inline std::string program_directory() {
    return program_directory_for(re::executable_dir());
}

// Routes, the try list and the licences. program_dir_for moves the folder exactly inside an app.
inline std::string resource_directory_for(const std::string& exe_dir) {
    return program_directory_for(exe_dir, "") == exe_dir ? exe_dir : path_join(exe_dir, "../Resources");
}
inline std::string resource_directory() {
    return resource_directory_for(re::executable_dir());
}

}  // namespace sacred
