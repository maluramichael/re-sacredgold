#pragma once
// The steps of the big demons jolt the screen (0x6395D0): at the moments the walking motion names for its feet.
#include <cstdint>
#include <map>

namespace sacred::game {

class GameSession;

// Did a looping motion pass the share `at` of its length between two frames?
bool motion_passed(double from, double to, double at);

class HeavySteps {
public:
    static constexpr int32_t kBigDemon = 53;

    void update(GameSession& s);

private:
    std::map<uint32_t, double> share_;  // creature: where its walking motion was in the last frame, 0 to 1
};

}  // namespace sacred::game
