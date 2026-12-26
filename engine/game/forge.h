#pragma once
// The forge's ritual of quest 72 and 73: the five elements (CreateObj types 911 to 915, air first) and their signal
// (SetObjState 0x3C, 0x48AE90 to 0x5A48E0, which sets the particle system's signal bit at 0x5A4E17). The game keeps only
// what a save needs, in WorldObject::pose and pose_time: the time an element was laid, then the time of its signal and
// how far it had faded in. scene/forge_fx.h draws it.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace sacred::game {

constexpr int32_t kForgeAirElement = 911;
constexpr uint16_t kForgeSignal = 0x3C;
constexpr double kForgeFadeIn = 0.5;  // per second (0x7A7500)

inline bool is_forge_element(int32_t type) {
    return type >= kForgeAirElement && type <= 915;
}

// pose of a signalled element: 1000 plus the percent of its fade at the signal. Below 1000: not signalled.
constexpr uint16_t kForgeSignalled = 1000;

inline uint16_t forge_signalled_pose(double age) {
    return uint16_t(kForgeSignalled + std::lround(std::clamp(age * kForgeFadeIn, 0.0, 1.0) * 100.0));
}

}  // namespace sacred::game
