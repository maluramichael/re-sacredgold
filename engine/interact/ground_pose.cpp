#include "interact/ground_pose.h"

#include <cmath>

namespace sacred::interact {
namespace {

constexpr double kRises = 190.0;      // 0x559BF0
constexpr double kGravity = 290.81;   // 0x44DFE0
constexpr double kStep = 1.0 / 60.0;  // Bildzeit, mit der der erste Schritt gerechnet wird

}  // namespace

bool lies_upright(uint32_t type) {
    return (type >= 5120 && type <= 5135) || (type >= 5375 && type <= 5631);
}

double throw_seconds(double ground_height) {
    if (ground_height >= kRises * kStep) return kStep;
    // Spätere Nullstelle von kRises t - kGravity t^2 / 2 = Bodenhöhe.
    return (kRises + std::sqrt(kRises * kRises - 2.0 * kGravity * ground_height)) / kGravity;
}

Vec3 thrown_rest_angles(uint32_t type, double ground_height, rules::Random& r) {
    if (lies_upright(type)) return Vec3{};
    const double t = throw_seconds(ground_height);
    const float x = float((r.roll(0, 12) - 6) * t);
    const float y = float((r.roll(0, 12) - 6) * t);
    const float z = float((r.roll(0, 12) - 6) * t);
    return Vec3{x, y, z};
}

}  // namespace sacred::interact
