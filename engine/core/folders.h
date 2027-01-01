#pragma once
// Where the program keeps what it writes and where the files that came with it lie. Both are the folder of the program,
// except inside a macOS app: writing into the bundle breaks its signature (docs/macos.md).
#include <re/user_dir.h>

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

// The launcher's id: engine and launcher mean the same user folder.
inline constexpr const char* kAppId = "re-sacredgold";

// Where to write what lies in program_directory(): the user folder if that one is read only (Program Files).
inline std::string data_directory() {
    return re::data_dir(kAppId, program_directory());
}
// A file the program reads and writes back. One in the user folder wins. From a read only program folder it is copied
// there once, so that nothing in it is lost.
enum class ProgramFolder { Writable, ReadOnly };
inline std::string player_file(const std::string& program_dir, const std::string& user_folder, ProgramFolder folder,
                               const std::string& name) {
    std::string user = path_join(user_folder, name);
    const std::string beside = path_join(program_dir, name);
    if (file_exists(user)) return user;
    const std::string target =
        path_join(re::choose_data_dir(program_dir, user_folder, folder == ProgramFolder::Writable), name);
    if (target != beside && file_exists(beside)) write_file(target, read_file(beside));
    return target;
}
inline std::string player_file(const std::string& name) {
    const std::string program = program_directory(), data = data_directory();
    return player_file(program, re::user_dir(kAppId),
                       data == program ? ProgramFolder::Writable : ProgramFolder::ReadOnly, name);
}

// Routes, the try list and the licences. program_dir_for moves the folder exactly inside an app.
inline std::string resource_directory_for(const std::string& exe_dir) {
    return program_directory_for(exe_dir, "") == exe_dir ? exe_dir : path_join(exe_dir, "../Resources");
}
inline std::string resource_directory() {
    return resource_directory_for(re::executable_dir());
}

}  // namespace sacred
