// Kernbausteine ohne Spieldaten: Inflate gegen Testvektoren (erzeugt mit Pythons zlib, Stufe 9, 1 und 0),
// Bilder, Mod-Überlagerung.
#include "platform/os.h"

#include <cstdio>
#include <string>
#include <vector>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "core/folders.h"
#include "core/image.h"
#include "core/image_file.h"
#include "game/save_io.h"
#include "model/grn.h"
#include "mods/mod_set.h"
#include "re/inflate.h"
#include "re/launcher/system.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::vector<uint8_t> from_hex(const char* hex) {
    std::vector<uint8_t> out;
    for (const char* p = hex; p[0] && p[1]; p += 2) {
        unsigned v = 0;
        std::sscanf(p, "%2x", &v);
        out.push_back(uint8_t(v));
    }
    return out;
}

const char kDynamic[] =
    "78da0b4e4c2e4a4d5170cfcf4951081e650f3b36032313330b2b1b3b072717370f2f1fbf80a090b088a898b884a494b48cac9cbc82a292"
    "b28aaa9aba86a696b68eae9ebe81a191b189a999b985a595b58dad9dbd83a393b38bab9bbb87a797b78faf9f7f4060507048685878446454"
    "744c6c5c7c426252724a6a5a7a466656764e6e5e7e4161517149695979456555754d6d5d7d436353734b6b5b7b476757774f6f5fff848993"
    "264f993a6dfa8c99b366cf993b6ffe82858b162f59ba6cf98a95ab56af59bb6efd868d9b366fd9ba6dfb8e9dbb76efd9bb6fff8183870e1f"
    "397aecf88993a74e9f397beefc858b972e5fb97aedfa8d9bb76edfb97beffe83878f1e3f79faecf98b97af5ebf79fbeefd878f9f3e7ff9fa"
    "edfb8f9fbf7efff9fbef3f008aa82350";
const char kFixed[] = "78014b4c4a4e8421858cc49c9c7c00404d06c9";
const char kStored[] =
    "78010164009bff000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f"
    "303132333435363738393a3b3c3d3e3f404142434445464748494a4b4c4d4e4f505152535455565758595a5b5c5d5e5f606162638b7c1357";

}  // namespace

SACRED_TEST(core_inflate_vectors) {
    std::string text;
    for (int i = 0; i < 40; ++i) text += "Sacred Gold ";
    std::vector<uint8_t> dyn_expect(text.begin(), text.end());
    for (int i = 0; i < 256; ++i) dyn_expect.push_back(uint8_t(i));
    std::vector<uint8_t> v = from_hex(kDynamic);
    check(re::zlib_decompress(ByteView(v.data(), v.size())) == dyn_expect,
          "dynamische Huffman-Blöcke (Stufe 9, 736 Byte)");

    const std::string fix = "abcabcabcabc hallo";
    v = from_hex(kFixed);
    check(re::zlib_decompress(ByteView(v.data(), v.size())) == std::vector<uint8_t>(fix.begin(), fix.end()),
          "feste Huffman-Blöcke (Stufe 1)");

    std::vector<uint8_t> stored_expect;
    stored_expect.reserve(100);
    for (int i = 0; i < 100; ++i) stored_expect.push_back(uint8_t(i));
    v = from_hex(kStored);
    check(re::zlib_decompress(ByteView(v.data(), v.size())) == stored_expect, "gespeicherter Block (Stufe 0)");

    // Kaputte Prüfsumme muss auffallen.
    v = from_hex(kFixed);
    v.back() ^= 1;
    bool threw = false;
    try {
        re::zlib_decompress(ByteView(v.data(), v.size()));
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "falsche Adler-32-Prüfsumme wird gemeldet");
}

SACRED_TEST(core_argb4444) {
    check(argb4444_to_8888(0xf000) == 0xff000000u, "ARGB4444 Alpha voll, schwarz");
    check(argb4444_to_8888(0x0fff) == 0x00ffffffu, "ARGB4444 durchsichtig, weiß");
    check(argb4444_to_8888(0x8421) == 0x88442211u, "ARGB4444 Kanäle in Reihenfolge A R G B");
}

SACRED_TEST(core_image_blit) {
    Image dst(4, 4, 0xff000000u);
    Image src(2, 2, 0x80ffffffu);
    blit_alpha(dst, src, 3, 3);  // nur ein Pixel liegt im Ziel
    check((dst.at(3, 3) & 0xffffff) == 0x808080u, "Alpha-Mischung 50 Prozent weiß über schwarz");
    check(dst.at(2, 2) == 0xff000000u, "außerhalb der Quelle unverändert");
}

SACRED_TEST(core_vfs_overlay) {
    // Zwei Wurzeln im Temp-Ordner: Mod überlagert Spielverzeichnis.
    const std::string base = path_join(temp_directory(), "sacred_vfs_test");
    re::make_dirs(base);
    const std::string game = path_join(base, "game"), mods = path_join(base, "mods");
    const std::string mod_a = path_join(mods, "mod_a");
    re::make_dirs(game);
    re::make_dirs(path_join(game, "bin"));
    re::make_dirs(mods);
    re::make_dirs(mod_a);
    re::make_dirs(path_join(mod_a, "bin"));
    write_file(path_join(game, "bin/Balance.bin"), {1});
    write_file(path_join(game, "bin/World.bin"), {2});
    write_file(path_join(mod_a, "bin/Balance.bin"), {3});
    const std::string order = "# Kommentar\r\nmod_a\r\nfehlt_nicht_da\r\n";
    write_file(path_join(mods, "load_order.txt"), std::vector<uint8_t>(order.begin(), order.end()));

    Vfs vfs(game, mods);
    check(vfs.roots().size() == 2, "zwei Wurzeln (fehlender Mod-Ordner übersprungen)");
    check(read_file(vfs.require("bin/Balance.bin")) == std::vector<uint8_t>{3}, "Mod-Datei gewinnt");
    check(read_file(vfs.require("bin/World.bin")) == std::vector<uint8_t>{2}, "ohne Mod-Datei das Original");
    check(vfs.find_all("bin/Balance.bin").size() == 2, "find_all findet beide Fundstellen");
    check(vfs.find("bin/gibtsnicht.bin").empty(), "fehlende Datei gibt leeren Pfad");
}

// Paths are UTF-8 inside the engine: a folder with letters of three alphabets, which no Windows code page has together.
SACRED_TEST(core_file_names_utf8) {
    const std::string dir = path_join(temp_directory(), "sacred Müller Сакред 神聖");
    const std::string name = "Größe Привет 日本.txt", file = path_join(dir, name), copy = path_join(dir, "copy.txt");
    re::remove_file(file);
    re::remove_file(copy);
    re::remove_dir(dir);

    check(re::make_dirs(dir) && re::dir_exists(re::native_path(dir)), "folder created");
#ifdef _WIN32
    // Bytes read in the code page of the system would come back unchanged too, only the real name tells.
    wchar_t temp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, temp);
    check(GetFileAttributesW((std::wstring(temp) + L"sacred Müller Сакред 神聖").c_str()) != INVALID_FILE_ATTRIBUTES,
          "the folder has this name on the disk");
#endif
    write_file(file, {1, 2, 3});
    check(re::list_dir(dir, kOnlyFiles) == std::vector<std::string>{name} && re::list_dir(dir, kOnlyFolders).empty(),
          "the name comes back unchanged");
    check(file_exists(file) && read_file(file) == std::vector<uint8_t>{1, 2, 3}, "written and read");
    check(re::write_file(file, std::vector<uint8_t>{4, 5}) && re::list_dir(dir, kOnlyFiles).size() == 1,
          "replaced, no temporary file left");
    check(RandomAccessFile(file).read_at(1, 1) == std::vector<uint8_t>{5}, "read at a position");
    check(re::copy_file(file, copy, kReplaceExisting) && read_file(copy) == std::vector<uint8_t>{4, 5}, "copied");
    check(re::remove_file(copy) && re::remove_file(file) && !file_exists(file), "files deleted");
    check(re::remove_dir(dir) && !re::dir_exists(re::native_path(dir)), "folder deleted");
}

// load_order.txt as the launcher writes it (UTF-8) and as an old editor does (code page of the system).
SACRED_TEST(core_load_order_encodings) {
    const std::string folder = "Müller", mods = path_join(temp_directory(), "sacred_load_order_test");
    const std::string order = path_join(mods, "load_order.txt");
    re::make_dirs(mods);
    re::make_dirs(path_join(mods, folder));
    std::vector<std::string> lines{folder};
    std::string ansi;
    if (re::launcher::to_ansi(folder, &ansi)) lines.push_back(ansi);
    for (const std::string& line : lines) {
        write_file(order, std::vector<uint8_t>(line.begin(), line.end()));
        const auto set = ModSet::load("", mods);
        check(set->mods().size() == 1 && set->mods()[0].folder == folder,
              "the mod folder is found, " + std::to_string(line.size()) + " bytes in load_order.txt");
    }
    re::remove_file(order);
    re::remove_dir(path_join(mods, folder));
    re::remove_dir(mods);
}

// Pins the CRC-32 of anvil to the standard values: saves, the shared chest, models and PNG depend on them.
SACRED_TEST(core_crc32) {
    const std::string text = "123456789";
    const std::vector<uint8_t> bytes(text.begin(), text.end());
    const uint32_t standard = 0xCBF43926u;

    check(re::crc32(bytes.data(), bytes.size()) == standard, "CRC-32 of 123456789");
    check(re::crc32(bytes.data(), 0) == 0, "CRC-32 of empty input is 0");

    // A running value continues the checksum: two parts give the same result as one.
    const uint32_t head = re::crc32(bytes.data(), 4);
    check(re::crc32(bytes.data() + 4, bytes.size() - 4, head) == standard, "CRC-32 in two parts");
}

// A macOS app must not write into itself: settings, saves and log go to the folder with the game data.
SACRED_TEST(app_bundle_folders) {
    const std::string bare = "/opt/sacred";
    check(program_directory_for(bare, "/home/u") == bare && resource_directory_for(bare) == bare,
          "a bare program keeps everything in its own folder");

    const std::string around = path_join(re::executable_dir(), "app-bundle-test");
    const std::string bundle = around + "/Sacred Gold.app/Contents/MacOS";
    check(program_directory_for(bundle, "/home/u") == path_join("/home/u", "Games/sacred"),
          "an app without game data beside it uses ~/Games/sacred");
    check(resource_directory_for(bundle) == path_join(bundle, "../Resources"), "shipped files lie in Resources");

    re::make_dirs(re::native_path(path_join(around, "PAK")));
    write_file(path_join(around, "PAK/texture.pak"), {1});
    check(program_directory_for(bundle, "/home/u") == around, "game data beside the app wins");
    re::remove_file(path_join(around, "PAK/texture.pak"));
}
