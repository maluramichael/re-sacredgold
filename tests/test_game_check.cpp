#include <string>

#include "check.h"
#include "core/file.h"
#include "game_check.h"

using namespace sacred;
using namespace sacred::setup;
using sacred::test::check;

namespace {

void write(const std::string& path, const std::string& text) {
    check(re::write_file(path, std::vector<uint8_t>(text.begin(), text.end())), "written: " + path);
}

}  // namespace

SACRED_TEST(game_check_folder) {
    const std::string dir = path_join(temp_directory(), "sacred_test_game_check");
    // Other spellings than the check asks for: Linux has to find them too.
    const std::vector<std::string> folders = {"pak", "World", "Scripts", "Scripts/US"};
    const std::vector<std::string> files = {"pak/Texture.pak", "World/sectors.wldx", "Scripts/US/global.res"};
    re::make_dirs(dir);

    GameCheck c = check_game_dir(to_fs(dir));
#ifdef _WIN32
    const std::string first = "PAK\\texture.pak";
#else
    const std::string first = "PAK/texture.pak";
#endif
    check(c.state == GameState::Missing && from_fs(c.missing) == first, "empty folder: " + from_fs(c.missing));

    for (const std::string& f : folders) re::make_dirs(path_join(dir, f));
    for (const std::string& f : files) write(path_join(dir, f), "x");
    c = check_game_dir(to_fs(dir));
    check(c.state == GameState::Unknown && c.version.empty(), "other files: unknown version");

    for (const std::string& f : files) re::remove_file(path_join(dir, f));
    for (size_t i = folders.size(); i-- > 0;) re::remove_dir(path_join(dir, folders[i]));
    re::remove_dir(dir);
}

SACRED_TEST_DATA(game_check_gog) {
    const GameCheck c = check_game_dir(to_fs(game_dir));
    check(c.state == GameState::Known && from_fs(c.version) == "GOG 2.28",
          "the game folder is GOG 2.28 (Sacred.exe " + c.exe_sha256 + ")");
}
