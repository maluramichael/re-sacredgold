#pragma once
// Step names and bar fill of the loading screens (program start and loading a session), without a window.
#include <array>

namespace sacred::flow {

struct LoadStep {
    const char* name;
    float percent;
};

// Loading screen of the program start after the logos, as initApp does it: first the empty bar
// (drawLoadingScreen(0, 0), 0x816E37), then the steps with UI_SetLoadingProgress (0x75B2E0, percent and name, 0x816E4F
// to 0x8170E2).
inline constexpr std::array<LoadStep, 7> kStartupSteps = {{{"", 0},
                                                           {"TypeManager", 30},
                                                           {"TextureLoader", 50},
                                                           {"still TextureManager", 60},
                                                           {"Fonts", 70},
                                                           {"Balancing", 80},
                                                           {"Ready", 100}}};

// Steps of the original for a new game (0x60AD25 to 0x60C4D4): the bar jumps from step to step.
// Scripts: the code says 98, but in the oracle (slice1a p05-laden-002 and -003, 1.2 and 1.8 s after the click) the bar
// stands at a fill of 754 and 755 pixels, which is 95.3 to 95.5 percent: the value seems to grow slowly there. The
// engine takes 95.4.
inline constexpr std::array<LoadStep, 8> kLoadSteps = {{{"Initializing", 0},
                                                        {"Mixloader", 10},
                                                        {"Views", 30},
                                                        {"Initgame", 60},
                                                        {"Initquest", 70},
                                                        {"Openquest", 90},
                                                        {"Scripts", 95.4f},
                                                        {"Ready", 100}}};

enum class LoadKind { NewGame, SaveFromMenu, SaveFromGame };

struct LoadingBar {
    const char* step;  // empty: no name shown
    float fill;        // 0 to 1
};

// phase: 0 world, 1 session, 2 drawing and models, 3 done (GameShell::loading_step). session_progress: 0 to 1, counts
// from phase 1 on.
LoadingBar loading_bar(LoadKind kind, int phase, float session_progress);

}  // namespace sacred::flow
