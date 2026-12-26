// The forge ritual of quest 72 and 73 (scene/forge_fx.h): the timing read from 0x7A7500 and 0x7A7F50.
#include <cmath>

#include "check.h"
#include "game/forge.h"
#include "scene/forge_fx.h"

using namespace sacred;
using sacred::test::check;

namespace {
bool close_to(double a, double b) {
    return std::fabs(a - b) < 1e-4;
}
}  // namespace

SACRED_TEST(forge_fx_timing) {
    check(close_to(scene::forge_element(0, -1).fade, 0) && close_to(scene::forge_element(1, -1).fade, 0.5) &&
              close_to(scene::forge_element(9, -1).fade, 1),
          "an element fades in over 2 s and waits");
    const scene::ForgeLook half = scene::forge_element(21, 1);
    check(close_to(half.scale, 0.6) && close_to(half.fade, 1) && half.shown(), "after the signal it narrows first");
    check(close_to(scene::forge_element(23, 3).fade, 1 - 0.8 * 0.625), "then it fades");
    check(scene::forge_element(30, 3.6).shown() && !scene::forge_element(30, 3.7).shown() &&
              close_to(scene::forge_element(30, 5.625).after, 2),
          "gone after 2.375 s and 1.25 s");
    // Signalled right after it was laid (the fifth element): the fade it had is what fades.
    check(close_to(scene::forge_element(2.5, 2.375).fade, 0.0625), "the signal keeps the fade reached");

    check(scene::forge_quake(2) == 0 && close_to(scene::forge_quake(3), 2) && close_to(scene::forge_quake(10), 16) &&
              close_to(scene::forge_quake(11), 6) && scene::forge_quake(12) == 0,
          "the quake grows to 16 pixels and dies down");
    check(scene::forge_beam_fade(0) == 0 && close_to(scene::forge_beam_fade(0.1), 0.5) &&
              close_to(scene::forge_beam_fade(5), 1) && close_to(scene::forge_beam_fade(6.1), 0.5) &&
              scene::forge_beam_fade(6.3) == 0,
          "the beam stands for about 6 s");
    check(game::forge_signalled_pose(0.5) == 1025 && game::forge_signalled_pose(60) == 1100, "pose keeps the fade");
}
