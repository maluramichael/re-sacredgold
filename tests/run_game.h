#pragma once
// Runs the built game beside the test program, for checks of the real program flow.
#include <string>
#include <vector>

namespace sacred::test {

// The game beside the test program (sacred.exe, elsewhere sacred).
std::string game_program();

// Runs args[0] with the other arguments and returns the log of the run ('/' in paths on every platform). ended: it left
// by itself with exit code 0; after two minutes it is ended. The run takes its switches for a hidden, silent game from
// args (-background).
std::string run_game(const std::vector<std::string>& args, bool& ended);

}  // namespace sacred::test
