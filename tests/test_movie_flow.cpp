// Movie sound in the real game: starts sacred beside this test program, hidden and silent, goes from the logos through
// a new game to the film of act 1 and reads from its log that sound with a level reached the output for each movie.
// The player alone is in test_video.cpp; it stays green if the game never asks for sound.
#include <cstdio>
#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "run_game.h"
#include "video/movie_player.h"

using sacred::test::check;
using sacred::test::run_game;

namespace {

// Every movie runs a few seconds, the film of act 1 starts by itself right after the intro.
constexpr const char* kScript =
    "await logos; +3000:skip; +3000:skip; await menu; +300:click campaign; +500:hero 1; +300:click start; "
    "await movie; +5000:skip; +3000:skip; await game; +200:quit";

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
    const std::string exe = sacred::test::game_program();
    if (!sacred::file_exists(exe)) {
        check(false, exe + " is missing (tools/build.py, build-mac.sh)");
        return;
    }
    bool ended = false;
    const std::string log =
        run_game({exe, "-data", game_dir, "-background", "-original", "-realtime", "-script", kScript}, ended);
    check(ended, "game flow: run from the logos to the film of act 1 ends by itself");
    if (!ended) std::printf("%s\n", log.c_str());
    for (const char* movie : {"ASCARON.WMV", "OEM.WMV", "INTRO.WMV", "act1.WMV"}) check_sound(log, movie);
}
