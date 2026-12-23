// Movie sound in the real game: starts sacred beside this test program, hidden and silent, goes from the logos through
// a new game to the film of act 1 and reads from its log that sound with a level reached the output for each movie.
// The player alone is in test_video.cpp; it stays green if the game never asks for sound.
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "video/movie_player.h"

using sacred::test::check;

namespace {

constexpr unsigned kTimeLimit = 120;  // seconds, the run takes about 20

// Every movie runs a few seconds, the film of act 1 starts by itself right after the intro.
constexpr const char* kScript =
    "await logos; +3000:skip; +3000:skip; await menu; +300:click campaign; +500:hero 1; +300:click start; "
    "await movie; +5000:skip; +3000:skip; await game; +200:quit";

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
    const std::string log = sacred::path_join(sacred::exe_directory(), "sacred.log");
    if (!sacred::file_exists(log)) return "";
    const std::vector<uint8_t> bytes = sacred::read_file(log);
    std::string text(bytes.begin(), bytes.end());
    std::replace(text.begin(), text.end(), '\\', '/');  // the movie paths, as check_sound looks for them
    return text;
}
#else
// Runs the program and returns what it prints, its log included. ended: it left by itself with exit code 0.
std::string run_game(std::vector<std::string> args, bool& ended) {
    ended = false;
    int ends[2];
    if (pipe(ends) != 0) return "";
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (std::string& a : args) argv.push_back(a.data());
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

// The movie's sound line comes after the lines with its file name and before the next movie.
void check_sound(const std::string& log, const std::string& movie) {
    const size_t start = log.rfind("movie/" + movie);
    double seconds = 0;
    int peak = 0;
    if (start != std::string::npos) {
        const std::string part = log.substr(start, log.find("movie/", start + 1) - start);
        const size_t line = part.find("Filmton: ");
        if (line != std::string::npos)
            std::sscanf(part.c_str() + line, "Filmton: %lf s ausgegeben, Spitze %d", &seconds, &peak);
    }
    check(seconds > 1 && peak > 300,
          "game flow: sound of " + movie + ": " + std::to_string(seconds) + " s, peak " + std::to_string(peak));
}

}  // namespace

SACRED_TEST_DATA(movie_sound_game_flow) {
    std::string why;
    if (!sacred::movies_available(&why)) {
        std::printf("übersprungen: Filme nicht abspielbar (%s)\n", why.c_str());
        return;
    }
#ifdef _WIN32
    const char* const program = "sacred.exe";
#else
    const char* const program = "sacred";
#endif
    const std::string exe = sacred::path_join(sacred::exe_directory(), program);
    if (!sacred::file_exists(exe)) {
        check(false, std::string(program) + " is missing beside the test program (tools/build.ps1, build-mac.sh)");
        return;
    }
    bool ended = false;
    const std::string log =
        run_game({exe, "-data", game_dir, "-background", "-original", "-realtime", "-script", kScript}, ended);
    check(ended, "game flow: run from the logos to the film of act 1 ends by itself");
    if (!ended) std::printf("%s\n", log.c_str());
    for (const char* movie : {"ASCARON.WMV", "OEM.WMV", "INTRO.WMV", "act1.WMV"}) check_sound(log, movie);
}
