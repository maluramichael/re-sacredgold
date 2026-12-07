// Eigener Temp-Ordner je Build: Die Fälle legen unter %TEMP% Ordner mit festen Namen an und räumen sie vorher leer.
// Zwei Testläufe aus verschiedenen Worktrees (oder normal und ASan) löschten sich so gegenseitig die Dateien.
// TMP/TEMP gelten auch für gestartete Programme (Launcher, Spiel).
// ponytail: zwei Läufe derselben Exe teilen sich den Ordner weiter; je Prozess erst, wenn das jemand braucht.
#include <windows.h>

#include <string>

namespace {

[[maybe_unused]] const bool kOwnTemp = [] {
    char exe[MAX_PATH];
    const DWORD n = GetModuleFileNameA(nullptr, exe, MAX_PATH);
    if (!n || n >= MAX_PATH) return false;
    std::string dir(exe, n);
    dir = dir.substr(0, dir.find_last_of('\\')) + "\\test-temp";
    if (!CreateDirectoryA(dir.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
    return SetEnvironmentVariableA("TMP", dir.c_str()) && SetEnvironmentVariableA("TEMP", dir.c_str());
}();

}  // namespace
