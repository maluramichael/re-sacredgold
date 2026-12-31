#include "core/log.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/utsname.h>
#endif

#include <cstdarg>
#include <cstdio>

#include "core/file.h"

namespace sacred {
namespace {
FILE* g_log = nullptr;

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

void log_open(const std::string& path) {
    log_close();
    g_log = open_file(path, "w");
}

void log_close() {
    if (g_log) std::fclose(g_log);
    g_log = nullptr;
}

void log_head(const char* version) {
    log_line("re-sacredgold %s", version);
    log_line("System: %s", system_name().c_str());
}

void log_line(const char* fmt, ...) {
    char buf[2048];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
#ifdef _WIN32
    OutputDebugStringA(buf);
    OutputDebugStringA("\n");
#else
    std::fprintf(stderr, "%s\n", buf);
#endif
    if (g_log) {
        std::fprintf(g_log, "%s\n", buf);
        std::fflush(g_log);
    }
}

}  // namespace sacred
