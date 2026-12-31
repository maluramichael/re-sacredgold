#include "run_game.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cstdint>

#include "core/file.h"

namespace sacred::test {
namespace {

constexpr unsigned kTimeLimit = 120;  // seconds, a run of a few films takes about 20

}  // namespace

std::string game_program() {
#ifdef _WIN32
    return path_join(re::executable_dir(), "sacred.exe");
#else
    return path_join(re::executable_dir(), "sacred");
#endif
}

#ifdef _WIN32
// Runs the program and returns its log: a window program prints nothing, the log is sacred.log beside it.
// ended: it left by itself with exit code 0.
std::string run_game(const std::vector<std::string>& args, bool& ended) {
    ended = false;
    std::string cmd;
    for (const std::string& a : args) cmd += "\"" + a + "\" ";
    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessA(nullptr, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return "";
    DWORD code = 124;
    if (WaitForSingleObject(pi.hProcess, kTimeLimit * 1000) == WAIT_OBJECT_0)
        GetExitCodeProcess(pi.hProcess, &code);
    else
        TerminateProcess(pi.hProcess, 124);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    ended = code == 0;
    const std::string log = path_join(re::executable_dir(), "sacred.log");
    if (!file_exists(log)) return "";
    const std::vector<uint8_t> bytes = read_file(log);
    std::string text(bytes.begin(), bytes.end());
    std::replace(text.begin(), text.end(), '\\', '/');  // the movie paths, as check_sound looks for them
    return text;
}
#else
// Runs the program and returns what it prints, its log included. ended: it left by itself with exit code 0.
std::string run_game(const std::vector<std::string>& args, bool& ended) {
    ended = false;
    std::vector<std::string> owned = args;  // execv wants mutable strings
    int ends[2];
    if (pipe(ends) != 0) return "";
    std::vector<char*> argv;
    argv.reserve(owned.size() + 1);
    for (std::string& a : owned) argv.push_back(a.data());
    argv.push_back(nullptr);
    const pid_t child = fork();
    if (child == 0) {
        alarm(kTimeLimit);  // stays set across execv and ends a run that hangs
        dup2(ends[1], STDOUT_FILENO);
        dup2(ends[1], STDERR_FILENO);
        close(ends[0]);
        close(ends[1]);
        execv(argv[0], argv.data());
        _exit(127);
    }
    close(ends[1]);
    std::string out;
    char buf[4096];
    for (ssize_t n = 0; (n = read(ends[0], buf, sizeof(buf))) > 0;) out.append(buf, size_t(n));
    close(ends[0]);
    int status = -1;
    if (child > 0) waitpid(child, &status, 0);
    ended = WIFEXITED(status) && WEXITSTATUS(status) == 0;
    return out;
}
#endif

}  // namespace sacred::test
