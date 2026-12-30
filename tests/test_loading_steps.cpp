// Step names and bar fill of the loading screens (engine/flow/loading_steps.h), without game data.
#include <cmath>
#include <cstddef>
#include <iterator>
#include <string>

#include "check.h"
#include "flow/loading_steps.h"

using namespace sacred::flow;
using sacred::test::check;

namespace {

struct Expected {
    int phase;
    float progress;  // of the session
    const char* step;
    float fill;
};

bool shows(const LoadingBar& bar, const char* step, float fill) {
    return std::string(bar.step) == step && std::fabs(bar.fill - fill) < 0.0001f;
}

template <std::size_t N>
void check_load(LoadKind kind, const Expected (&cases)[N]) {
    for (const Expected& e : cases)
        check(shows(loading_bar(kind, e.phase, e.progress), e.step, e.fill),
              "phase " + std::to_string(e.phase) + " at " + std::to_string(e.progress) + ": " + e.step);

    float before = 0;
    bool forward = true;
    for (int phase = 0; phase <= 3; ++phase)
        for (int i = 0; i <= 100; ++i) {
            const float fill = loading_bar(kind, phase, float(i) / 100.0f).fill;
            forward = forward && fill >= before;
            before = fill;
        }
    check(forward, "the bar never goes back");
}

}  // namespace

SACRED_TEST(loading_steps_new_game) {
    const Expected cases[] = {
        {0, 0.0f, "Initializing", 0.0f}, {1, 0.0f, "Mixloader", 0.10f},  {1, 0.25f, "Views", 0.30f},
        {1, 0.63f, "Initgame", 0.60f},   {1, 0.76f, "Initquest", 0.70f}, {1, 1.0f, "Openquest", 0.90f},
        {2, 1.0f, "Scripts", 0.954f},    {3, 1.0f, "Ready", 1.0f},
    };
    check_load(LoadKind::NewGame, cases);
}

SACRED_TEST(loading_steps_save_from_menu) {
    const Expected cases[] = {
        {0, 0.0f, "Mixloader", 0.03f}, {1, 0.0f, "Mixloader", 0.03f},         {1, 0.26f, "Initgame", 0.06f},
        {1, 0.99f, "Initgame", 0.06f}, {2, 1.0f, "Loading savegame", 0.949f}, {3, 1.0f, "Loading savegame", 0.949f},
    };
    check_load(LoadKind::SaveFromMenu, cases);
}

SACRED_TEST(loading_steps_save_from_game) {
    const Expected cases[] = {
        {0, 0.0f, "", 0.05f}, {1, 0.0f, "", 0.10f},  {1, 0.5f, "", 0.50f},
        {1, 1.0f, "", 0.90f}, {2, 1.0f, "", 0.954f}, {3, 1.0f, "", 1.0f},
    };
    check_load(LoadKind::SaveFromGame, cases);
}

SACRED_TEST(loading_steps_program_start) {
    const LoadStep want[] = {{"", 0},       {"TypeManager", 30}, {"TextureLoader", 50}, {"still TextureManager", 60},
                             {"Fonts", 70}, {"Balancing", 80},   {"Ready", 100}};
    bool same = std::size(want) == kStartupSteps.size();
    for (std::size_t i = 0; same && i < kStartupSteps.size(); ++i)
        same = std::string(kStartupSteps[i].name) == want[i].name && kStartupSteps[i].percent == want[i].percent;
    check(same, "steps of the program start");
}
