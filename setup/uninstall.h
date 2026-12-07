#pragma once
// Deinstallation ohne Fenster (docs/installer.md), damit sacred_test sie in eigenen Temp-Ordnern prüfen kann
// (tests/test_setup.cpp). Die laufende Kopie des Setups kann sich nicht selbst löschen: das übernimmt ein kurz
// wartendes cmd. Es startet erst, wenn run_setup fertig ist, also unmittelbar vor dem Programmende. Vorher darf es
// nicht laufen: solange eine Meldung offen ist, ist die Exe gesperrt, und das cmd gibt nach rund 2 s auf.
#include <functional>
#include <string>

namespace sacred::setup {

constexpr wchar_t kExeName[] = L"re-sacredgold.exe";
constexpr wchar_t kSetupName[] = L"re-sacredgold-setup.exe";
constexpr wchar_t kLauncherName[] = L"re-sacredgold-launcher.exe";
constexpr wchar_t kLinkName[] = L"re-sacredgold.lnk";                 // zeigt auf den Launcher (docs/launcher.md)
constexpr wchar_t kDirectLinkName[] = L"re-sacredgold (direct).lnk";  // Engine ohne Launcher, mit -data
constexpr wchar_t kLicenseName[] = L"LICENSE.txt";                    // LICENSE und NOTICE des Repos (Karte 3641)
constexpr wchar_t kNoticeName[] = L"NOTICE.txt";

// Vorgemerktes Selbstlöschen. Starten kann es nur run_setup.
class SelfDelete {
public:
    void schedule(const std::wstring& file, const std::wstring& dir) { file_ = file, dir_ = dir; }
    bool scheduled() const { return !file_.empty(); }

private:
    friend int run_setup(const std::function<int(SelfDelete&)>& body);
    void start() const;
    std::wstring file_, dir_;
};

// Der ganze Programmablauf: body zeigt Fenster und Meldungen und kehrt zurück, wenn das Programm enden soll. Danach
// startet das vorgemerkte Selbstlöschen als letzte Handlung. Liefert den Exitcode von body.
int run_setup(const std::function<int(SelfDelete&)>& body);

struct InstallPaths {
    std::wstring dir;           // %LOCALAPPDATA%\Programs\re-sacredgold
    std::wstring start_menu;    // Startmenü-Ordner
    std::wstring desktop_link;  // Verknüpfung auf dem Desktop
    std::wstring registry_key;  // Apps-Eintrag unter HKCU, leer: keiner (Tests)
    std::wstring self;          // Pfad des laufenden Setups
};

// Entfernt Programm, Launcher, LICENSE.txt und NOTICE.txt, Protokoll, Verknüpfungen und Apps-Eintrag. saves\, mods\ und
// die Einstellungen (sacred.ini, launcher.ini) bleiben, dann bleibt auch der Ordner. Läuft das Setup aus dem
// Programmordner, wird das Löschen seiner Kopie und des Ordners in later vorgemerkt. false mit *error, wenn Engine oder
// Launcher noch laufen; dann ist nichts entfernt außer dem, was sich vorher löschen ließ, und nichts vorgemerkt.
bool remove_installation(const InstallPaths& p, SelfDelete& later, std::wstring* error);

}  // namespace sacred::setup
