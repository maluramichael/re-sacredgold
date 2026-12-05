// Prüfung der Spielfassung im Setup (setup/game_check.h): SHA256 gegen einen Normwert, echte GOG-Fassung bekannt,
// leerer Ordner ohne Spieldaten, Ordner mit fremden Dateien als unbekannte Fassung.
#include <windows.h>

#include <cstdio>
#include <string>

#include "check.h"
#include "game_check.h"

using namespace sacred::setup;
using sacred::test::check;

namespace {

std::wstring widen(const std::string& s) {
    wchar_t buf[MAX_PATH] = {};
    MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, buf, MAX_PATH);
    return buf;
}

void write(const std::wstring& path, const char* text) {
    FILE* f = _wfopen(path.c_str(), L"wb");
    if (!f) return;
    std::fputs(text, f);
    std::fclose(f);
}

}  // namespace

SACRED_TEST_DATA(setup_game_check) {
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring dir = std::wstring(tmp) + L"re-sacredgold-test-setup";
    CreateDirectoryW(dir.c_str(), nullptr);

    // SHA256("abc") laut FIPS 180-2, Anhang B.1.
    write(dir + L"\\Sacred.exe", "abc");
    check(sha256_file(dir + L"\\Sacred.exe") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
          "SHA256 von \"abc\" stimmt");

    GameCheck c = check_game_dir(dir);
    check(c.state == GameState::Missing && c.missing == L"PAK\\texture.pak", "Ordner ohne Spieldaten: fehlt PAK\\texture.pak");

    const wchar_t* sub[] = {L"\\PAK", L"\\World", L"\\scripts", L"\\scripts\\us"};
    for (const wchar_t* s : sub) CreateDirectoryW((dir + s).c_str(), nullptr);
    write(dir + L"\\PAK\\texture.pak", "x");
    write(dir + L"\\World\\sectors.wldx", "x");
    write(dir + L"\\scripts\\us\\global.res", "x");
    c = check_game_dir(dir);
    check(c.state == GameState::Unknown && c.version.empty(), "fremde Dateien: unbekannte Fassung");

    DeleteFileW((dir + L"\\scripts\\us\\global.res").c_str());
    DeleteFileW((dir + L"\\World\\sectors.wldx").c_str());
    DeleteFileW((dir + L"\\PAK\\texture.pak").c_str());
    DeleteFileW((dir + L"\\Sacred.exe").c_str());
    for (int i = 3; i >= 0; --i) RemoveDirectoryW((dir + sub[i]).c_str());
    RemoveDirectoryW(dir.c_str());

    c = check_game_dir(widen(game_dir));
    check(c.state == GameState::Known && c.version == L"GOG 2.28",
          "Spielverzeichnis als GOG 2.28 erkannt (Sacred.exe " + c.exe_sha256 + ")");
}
