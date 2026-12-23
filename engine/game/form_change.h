#pragma once
// What the Vampiress's change of form shows and sounds like (docs/combat/nachtform.md), apart from the art itself: her
// own art uses it (arts_night_form.cpp), and so does the engine of another player who only knows how far she is
// (coop/remote_forms.h).
#include <cstdint>
#include <vector>

#include "game/arts.h"

namespace sacred::game {

constexpr uint16_t kChangeArt = 1022;    // into the night form; 1023 back shows the same effect
constexpr int kChangeSlot = 144;         // motion of both
constexpr double kChangeAt = 0.5;        // part of the motion at which she changes
constexpr uint16_t kChangeSound = 2079;  // VAMP_VAMPIRISMUS (0x513D65), only into the night form
constexpr uint16_t kRanOutSound = 2085;  // 0x5306A9
constexpr double kRanOutShown = 0.5;     // seconds FormClock tells that the time ran out
constexpr double kChangeRadius = 80;     // world units
constexpr uint32_t kToNightColor = 0xff8030a0u, kToDayColor = 0xffd0a0a0u;

// The balls of light that circle a point during a change into the night form. Without state: each place follows from
// the clock. None once she has changed.
std::vector<ArtVisual> change_comets(double x, double y, int floor, const FormClock& c);
// The ring around her when the time of the night form is over (0x587ED0).
ArtFx ran_out_fx(double x, double y, int floor);

}  // namespace sacred::game
