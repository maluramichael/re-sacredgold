#pragma once
// Erkennt die Sacred-Gold-Installation des Spielers für re-sacredgold-setup.exe (docs/installer.md). Nur Windows-API
// (Registry, CryptoAPI), damit Setup und sacred_test dieselbe Prüfung benutzen (tests/test_setup.cpp).
#include <string>

namespace sacred::setup {

enum class GameState {
    Missing,  // keine Spieldaten im Ordner (PAK\texture.pak, World\sectors.wldx oder scripts\us\global.res fehlt)
    Known,    // Spieldaten da, Fassung bekannt (Hashes in game_check.cpp)
    Unknown,  // Spieldaten da, Fassung unbekannt: Setup warnt, installiert nur auf Nachfrage
};

struct GameCheck {
    GameState state = GameState::Missing;
    std::wstring version;     // z. B. "GOG 2.28", leer wenn unbekannt
    std::wstring missing;     // bei Missing: erste fehlende Datei, relativ zum Ordner
    std::string exe_sha256;   // SHA256 von Sacred.exe (klein, hex), leer wenn die Datei fehlt
    std::string text_sha256;  // SHA256 von scripts/us/global.res
};

GameCheck check_game_dir(const std::wstring& dir);

// SHA256 einer Datei als Hex (klein), leer bei Lesefehler. CryptoAPI mit PROV_RSA_AES, ab XP SP3.
std::string sha256_file(const std::wstring& path);

// Ordner einer GOG-Installation aus der Registry (GOG.com\Games\1207658688, "path"), sonst leer.
std::wstring find_gog_dir();

}  // namespace sacred::setup
