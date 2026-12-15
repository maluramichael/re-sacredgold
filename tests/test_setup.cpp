// Prüfung der Spielfassung im Setup (setup/game_check.h): SHA256 gegen einen Normwert, echte GOG-Fassung bekannt,
// leerer Ordner ohne Spieldaten, Ordner mit fremden Dateien als unbekannte Fassung. Deinstallation
// (setup/uninstall.h) in eigenen Temp-Ordnern: ohne Apps-Eintrag, ohne Meldungsfenster.
#include "platform/os.h"

#include <cstdio>
#include <string>
#include <vector>

#include "check.h"
#include "game_check.h"
#include "uninstall.h"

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

bool present(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// Nachgebaute Installation in einem eigenen Temp-Ordner, Verknüpfungen eingeschlossen.
struct FakeInstall {
    std::wstring root;
    InstallPaths paths;

    explicit FakeInstall(const wchar_t* name) {
        wchar_t tmp[MAX_PATH];
        GetTempPathW(MAX_PATH, tmp);
        root = std::wstring(tmp) + name + L"-" + std::to_wstring(GetCurrentProcessId());
        paths.dir = root + L"\\programm";
        paths.start_menu = root + L"\\startmenue";
        paths.desktop_link = root + L"\\" + kLinkName;
        paths.self = paths.dir + L"\\" + kSetupName;
        CreateDirectoryW(root.c_str(), nullptr);
        CreateDirectoryW(paths.dir.c_str(), nullptr);
        CreateDirectoryW(paths.start_menu.c_str(), nullptr);
        for (const std::wstring& f : files()) write(f, "x");
    }
    std::vector<std::wstring> files() const {
        return {paths.dir + L"\\" + kExeName,
                paths.dir + L"\\" + kLauncherName,
                paths.dir + L"\\" + kSetupName,
                paths.dir + L"\\" + kLicenseName,
                paths.dir + L"\\" + kNoticeName,
                paths.dir + L"\\sacred.log",
                paths.start_menu + L"\\" + kLinkName,
                paths.start_menu + L"\\" + kDirectLinkName,
                paths.desktop_link};
    }
    ~FakeInstall() {
        for (const std::wstring& f : files()) DeleteFileW(f.c_str());
        DeleteFileW((paths.dir + L"\\sacred.ini").c_str());
        RemoveDirectoryW(paths.start_menu.c_str());
        RemoveDirectoryW(paths.dir.c_str());
        RemoveDirectoryW(root.c_str());
    }
};

// Sperrt eine Datei wie eine laufende Exe: lesen ja, löschen nein.
HANDLE lock_file(const std::wstring& path) {
    return CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
}

// Wartet höchstens ms, bis der Pfad weg ist.
bool gone_within(const std::wstring& path, DWORD ms) {
    const DWORD start = GetTickCount();
    while (present(path) && GetTickCount() - start < ms) Sleep(100);
    return !present(path);
}

}  // namespace

// Karte 3458: das Selbstlöschen darf erst nach der Abschlussmeldung starten, sonst bleiben Kopie und Ordner liegen,
// wenn niemand binnen 2 s auf OK klickt. Der Programmablauf läuft hier wie im Setup durch run_setup; die offene
// Meldung ist eine Wartezeit länger als die des cmd, die laufende Exe ein offener Griff ohne Löschfreigabe.
SACRED_TEST(setup_uninstall_self_delete) {
    FakeInstall fake(L"re-sacredgold-test-uninstall");
    const std::wstring copy = fake.paths.self;
    wchar_t cwd[MAX_PATH] = {};
    GetCurrentDirectoryW(MAX_PATH, cwd);
    HANDLE running = INVALID_HANDLE_VALUE;
    bool removed = false, scheduled = false;
    const int rc = run_setup([&](SelfDelete& later) {
        running = lock_file(copy);
        // Start aus dem Explorer: der Programmordner ist der Arbeitsordner.
        SetCurrentDirectoryW(fake.paths.dir.c_str());
        removed = remove_installation(fake.paths, later, nullptr);
        scheduled = later.scheduled();
        Sleep(3500);  // "re-sacredgold has been removed." steht offen
        return 7;
    });
    CloseHandle(running);  // Programmende
    SetCurrentDirectoryW(cwd);
    check(removed && scheduled && rc == 7,
          "Deinstallation aus dem Programmordner: Selbstlöschen vorgemerkt, Exitcode durchgereicht");
    check(!present(fake.paths.dir + L"\\" + kExeName) && !present(fake.paths.dir + L"\\" + kLauncherName) &&
              !present(fake.paths.start_menu) && !present(fake.paths.desktop_link),
          "Engine, Launcher und Verknüpfungen sofort entfernt");
    check(gone_within(copy, 15000) && gone_within(fake.paths.dir, 5000),
          "auch nach langer Meldung verschwinden Kopie des Setups und Programmordner");
}

SACRED_TEST(setup_uninstall_paths) {
    {
        // Setup von anderswo gestartet: alles sofort weg, nichts vorzumerken; Einstellungen halten den Ordner.
        FakeInstall fake(L"re-sacredgold-test-uninstall-extern");
        fake.paths.self = fake.root + L"\\download.exe";
        write(fake.paths.dir + L"\\sacred.ini", "x");
        bool ok = false, scheduled = true;
        run_setup([&](SelfDelete& later) {
            ok = remove_installation(fake.paths, later, nullptr);
            scheduled = later.scheduled();
            return 0;
        });
        check(ok && !scheduled && !present(fake.paths.dir + L"\\" + kSetupName) &&
                  present(fake.paths.dir + L"\\sacred.ini"),
              "Setup von außen: Kopie direkt gelöscht, sacred.ini und Ordner bleiben");
    }
    {
        // Launcher läuft noch: Fehler, nichts vorgemerkt, die Kopie des Setups bleibt zum Wiederholen.
        FakeInstall fake(L"re-sacredgold-test-uninstall-gesperrt");
        HANDLE launcher = lock_file(fake.paths.dir + L"\\" + kLauncherName);
        bool ok = true, scheduled = true;
        std::wstring error;
        run_setup([&](SelfDelete& later) {
            ok = remove_installation(fake.paths, later, &error);
            scheduled = later.scheduled();
            return 1;
        });
        CloseHandle(launcher);
        check(!ok && !scheduled && !error.empty() && present(fake.paths.self),
              "laufender Launcher: Meldung, kein Selbstlöschen");
    }
}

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
    check(c.state == GameState::Missing && c.missing == L"PAK\\texture.pak",
          "Ordner ohne Spieldaten: fehlt PAK\\texture.pak");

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
