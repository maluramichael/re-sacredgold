// The head of sacred.log for reports of players. Writing and opening the log is anvil (re/log.h).
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/utsname.h>
#endif

#include <string>

#include "core/log.h"

namespace sacred {
namespace {

#ifdef _WIN32
std::string system_name() {
    // GetVersionEx answers 6.2 to a program without a manifest entry, ntdll does not.
    using GetVersion = LONG(WINAPI*)(OSVERSIONINFOW*);
    const auto get = reinterpret_cast<GetVersion>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    OSVERSIONINFOW v = {sizeof(v)};
    if (!get || get(&v) != 0) return "Windows, version unknown";
    BOOL wow64 = FALSE;
    IsWow64Process(GetCurrentProcess(), &wow64);
    return "Windows " + std::to_string(v.dwMajorVersion) + "." + std::to_string(v.dwMinorVersion) + "." +
           std::to_string(v.dwBuildNumber) + (wow64 ? ", 64 bit" : ", 32 bit");
}
#else
std::string system_name() {
    utsname u = {};
    if (uname(&u) != 0) return "unknown";
    return std::string(u.sysname) + " " + u.release + ", " + u.machine;
}
#endif

}  // namespace

void log_head(const char* version) {
    log_line("re-sacredgold %s", version);
    log_line("System: %s", system_name().c_str());
}

}  // namespace sacred
