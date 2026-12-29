// The check of the game folder (setup/game_check.h), the same for the setup and the launcher on every system: SHA-256
// against a norm value, the files that are missing, an unknown version, the real GOG release with game data.
#include <string>

#include "check.h"
#include "core/file.h"
#include "game_check.h"

using namespace sacred;
using namespace sacred::setup;
using sacred::test::check;

namespace {

void write(const std::string& path, const std::string& text) {
    check(write_file_atomic(path, std::vector<uint8_t>(text.begin(), text.end())), "written: " + path);
}

std::string hash_of(const std::string& path, const std::string& text) {
    write(path, text);
    return sha256_file(to_fs(path));
}

}  // namespace

// Vectors of FIPS 180-2, appendix B, and lengths around the padding at the end of a block.
SACRED_TEST(game_check_sha256) {
    const std::string file = path_join(temp_directory(), "sacred_test_sha256");
    check(hash_of(file, "abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "\"abc\"");
    check(hash_of(file, "") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "empty file");
    check(hash_of(file, "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
              "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
          "two blocks");
    check(hash_of(file, std::string(1000000, 'a')) ==
              "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0",
          "a million \"a\", more than the read buffer");
    remove_file(file);
    check(sha256_file(to_fs(file)).empty(), "a missing file has no hash");
}

SACRED_TEST(game_check_folder) {
    const std::string dir = path_join(temp_directory(), "sacred_test_game_check");
    // Other spellings than the check asks for: Linux has to find them too.
    const std::vector<std::string> folders = {"pak", "World", "Scripts", "Scripts/US"};
    const std::vector<std::string> files = {"pak/Texture.pak", "World/sectors.wldx", "Scripts/US/global.res"};
    make_directory(dir);

    GameCheck c = check_game_dir(to_fs(dir));
#ifdef _WIN32
    const std::string first = "PAK\\texture.pak";
#else
    const std::string first = "PAK/texture.pak";
#endif
    check(c.state == GameState::Missing && from_fs(c.missing) == first, "empty folder: " + from_fs(c.missing));

    for (const std::string& f : folders) make_directory(path_join(dir, f));
    for (const std::string& f : files) write(path_join(dir, f), "x");
    c = check_game_dir(to_fs(dir));
    check(c.state == GameState::Unknown && c.version.empty(), "other files: unknown version");

    for (const std::string& f : files) remove_file(path_join(dir, f));
    for (size_t i = folders.size(); i-- > 0;) remove_directory(path_join(dir, folders[i]));
    remove_directory(dir);
}

SACRED_TEST_DATA(game_check_gog) {
    const GameCheck c = check_game_dir(to_fs(game_dir));
    check(c.state == GameState::Known && from_fs(c.version) == "GOG 2.28",
          "the game folder is GOG 2.28 (Sacred.exe " + c.exe_sha256 + ")");
}
