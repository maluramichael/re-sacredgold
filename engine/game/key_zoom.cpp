#include "game/key_zoom.h"

#include <algorithm>

namespace sacred::game {

double KeyZoom::step(double zoom, double base, ZoomKey held, double dt) {
    // The original counts the extent of the view, 0.5 to 2 (0x95F928, 0x95F92C); plus makes it smaller.
    constexpr double kNearest = 0.5, kNormal = 1, kFarthest = 2;
    constexpr double kHeld = 1.5, kGlide = 2.5;  // extent in a second
    double extent = base / zoom;
    if (held != ZoomKey::None) {
        glide_ = held == ZoomKey::Plus ? -1 : 1;
        extent = std::clamp(extent + glide_ * kHeld * dt, kNearest, kFarthest);
        return base / extent;
    }
    if (glide_ == 0) return zoom;
    const double pace = extent <= kNormal ? kGlide / 2 : kGlide;
    const double next = extent + glide_ * pace * dt;
    const double stop = glide_ < 0 ? (extent > kNormal ? kNormal : kNearest) : (extent < kNormal ? kNormal : kFarthest);
    const bool at_step = extent == kNearest || extent == kNormal || extent == kFarthest;
    if (at_step || (glide_ < 0 ? next <= stop : next >= stop)) {
        extent = at_step ? extent : stop;
        glide_ = 0;
    } else {
        extent = next;
    }
    return base / extent;
}

}  // namespace sacred::game
