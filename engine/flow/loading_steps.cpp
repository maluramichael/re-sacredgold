#include "flow/loading_steps.h"

#include <cstddef>

namespace sacred::flow {

LoadingBar loading_bar(LoadKind kind, int phase, float session_progress) {
    // The engine sorts its own progress into the thresholds of the original.
    float p = 0.05f;
    if (phase >= 1) p = 0.10f + 0.80f * session_progress;
    if (phase == 2) p = 0.954f;
    if (phase >= 3) p = 1.0f;

    // Saved game (oracle saves-run, s10 and s16): from within the game one bar without a step name that runs through;
    // from the main menu the steps Mixloader, Initgame and "Loading savegame" at 3, 6 and 94.9 percent (fill 44, 67 and
    // 751 pixels).
    if (kind == LoadKind::SaveFromGame) return {"", p};
    if (kind == LoadKind::SaveFromMenu) {
        if (p < 0.30f) return {"Mixloader", 0.03f};
        if (p < 0.90f) return {"Initgame", 0.06f};
        return {"Loading savegame", 0.949f};
    }

    std::size_t step = 0;
    for (std::size_t k = 0; k < kLoadSteps.size(); ++k)
        if (p * 100.0f + 0.001f >= kLoadSteps[k].percent) step = k;
    return {kLoadSteps[step].name, kLoadSteps[step].percent / 100.0f};
}

}  // namespace sacred::flow
