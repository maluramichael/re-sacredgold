#include "uninstall.h"

#include <windows.h>

#include <vector>

namespace sacred::setup {
namespace {

bool exists(const std::wstring& p) {
    return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
}

}  // namespace

void SelfDelete::start() const {
    // ping wartet rund 2 s, bis dieses Programm weg ist. rd ohne /s scheitert, wenn noch Spielstände im Ordner
    // liegen, und lässt ihn dann stehen.
    const std::wstring cmd =
        L"cmd.exe /c ping -n 3 127.0.0.1 >nul & del /f /q \"" + file_ + L"\" & rd \"" + dir_ + L"\"";
    std::vector<wchar_t> line(cmd.begin(), cmd.end());
    line.push_back(0);
    // Arbeitsordner ausdrücklich: ein geerbter (der Programmordner beim Start aus dem Explorer) hielte rd auf.
    wchar_t system[MAX_PATH] = {};
    GetSystemDirectoryW(system, MAX_PATH);
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    if (CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                       system[0] ? system : nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

int run_setup(const std::function<int(SelfDelete&)>& body) {
    SelfDelete later;
    const int rc = body(later);
    if (later.scheduled()) later.start();
    return rc;
}

bool remove_installation(const InstallPaths& p, SelfDelete& later, std::wstring* error) {
    for (const wchar_t* name : {kExeName, kLauncherName}) {
        const std::wstring exe = p.dir + L"\\" + name;
        if (exists(exe) && !DeleteFileW(exe.c_str())) {
            if (error)
                *error = L"Could not remove " + exe +
                         L". Is re-sacredgold or its launcher still running? Close it and try again.";
            return false;
        }
    }
    DeleteFileW((p.dir + L"\\" + kLicenseName).c_str());
    DeleteFileW((p.dir + L"\\" + kNoticeName).c_str());
    DeleteFileW((p.dir + L"\\sacred.log").c_str());
    DeleteFileW((p.start_menu + L"\\" + kLinkName).c_str());
    DeleteFileW((p.start_menu + L"\\" + kDirectLinkName).c_str());
    RemoveDirectoryW(p.start_menu.c_str());
    DeleteFileW(p.desktop_link.c_str());
    if (!p.registry_key.empty()) RegDeleteKeyW(HKEY_CURRENT_USER, p.registry_key.c_str());
    const std::wstring setup = p.dir + L"\\" + kSetupName;
    if (lstrcmpiW(p.self.c_str(), setup.c_str()) == 0) {
        later.schedule(setup, p.dir);
    } else {
        DeleteFileW(setup.c_str());
        RemoveDirectoryW(p.dir.c_str());
    }
    return true;
}

}  // namespace sacred::setup
