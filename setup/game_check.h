#pragma once
// Erkennt die Sacred-Gold-Installation des Spielers, für re-sacredgold-setup.exe (docs/installer.md) und für den
// Launcher auf jedem System (docs/launcher.md). Tests: tests/test_game_check.cpp.
#include <string>

namespace sacred::setup {

// A path as the file system takes it: wide characters on Windows, UTF-8 elsewhere.
#ifdef _WIN32
using FsString = std::wstring;
#else
using FsString = std::string;
#endif
FsString to_fs(const std::string& utf8);
std::string from_fs(const FsString& text);

enum class GameState {
    Missing,  // keine Spieldaten im Ordner (PAK\texture.pak, World\sectors.wldx oder scripts\{us,de}\global.res fehlt)
    Known,    // Spieldaten da, Fassung bekannt (Hashes in game_check.cpp)
    Unknown,  // Spieldaten da, Fassung unbekannt: Setup warnt, installiert nur auf Nachfrage
};

struct GameCheck {
    GameState state = GameState::Missing;
    FsString version;         // z. B. "GOG 2.28", leer wenn unbekannt
    FsString missing;         // bei Missing: erste fehlende Datei, relativ zum Ordner
    std::string exe_sha256;   // SHA256 von Sacred.exe (klein, hex), leer wenn die Datei fehlt
    std::string text_sha256;  // SHA256 von scripts/us/global.res, sonst scripts/de/global.res
};

GameCheck check_game_dir(const FsString& dir);

// One line for sacred.log: the name of a known edition, else "unknown" with both hashes or the file that is missing.
std::string edition_text(const GameCheck& check);

// SHA256 einer Datei als Hex (klein), leer bei Lesefehler.
std::string sha256_file(const FsString& path);

#ifdef _WIN32
// Ordner einer GOG-Installation aus der Registry (GOG.com\Games\1207658688, "path"), sonst leer.
std::wstring find_gog_dir();
#endif

}  // namespace sacred::setup
