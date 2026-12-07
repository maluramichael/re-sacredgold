#include "flow/showcase.h"

#include <algorithm>
#include <cstdlib>

namespace sacred::flow {
namespace {
constexpr double kLogicHz = 60.0;  // flow::frame_dt mit festem Schritt
// So weit darf das Spiel hinter der Uhr liegen, bevor sie nachgestellt wird (Laden, Fenster gezogen, Rechner voll).
constexpr double kMaxLag = 0.1;
}  // namespace

bool parse_showcase_speed(const std::string& text, int& out) {
    if (text == "max") {
        out = kShowcaseUnlocked;
        return true;
    }
    if (text.empty() || text.size() > 3 || text.find_first_not_of("0123456789") != std::string::npos) return false;
    const int n = std::atoi(text.c_str());
    if (n < 1 || n > kMaxShowcaseSpeed) return false;
    out = n;
    return true;
}

int showcase_speed_step(int speed, int direction) {
    if (direction > 0) {
        for (int s = 1; s <= kMaxShowcaseSpeed; s *= 2)
            if (s > speed) return s;
        return kShowcaseUnlocked;
    }
    if (direction < 0) {
        for (int s = kMaxShowcaseSpeed; s > 1; s /= 2)
            if (s < speed) return s;
        return 1;
    }
    return speed;
}

std::string showcase_speed_caption(int speed) {
    return speed >= kShowcaseUnlocked ? "max" : std::to_string(speed) + "x";
}

void ShowcaseTempo::press(int steps) {
    if (sound_) return;  // der Ton liefe davon
    for (; steps > 0; --steps) speed_ = showcase_speed_step(speed_, 1);
    for (; steps < 0; ++steps) speed_ = showcase_speed_step(speed_, -1);
}

int ShowcaseTempo::effective(bool film, bool ended) const {
    if (ended) return 1;
    return film && !sound_ ? (std::max)(speed_, kShowcaseFilmSpeed) : speed_;
}

bool ShowcaseTempo::draws(double now, bool film, bool ended, bool forced) {
    const bool draw = forced || effective(film, ended) < kShowcaseThinSpeed || now >= next_;
    began_ = draw ? now : -1;
    return draw;
}

double ShowcaseTempo::wait_until(double now, bool film, bool ended) {
    if (began_ >= 0) next_ = now + (std::min)((std::max)(kShowcaseDrawGap, 2 * (now - began_)), kShowcaseMaxDrawGap);
    began_ = -1;
    const int s = effective(film, ended);
    if (s >= kShowcaseUnlocked) {
        due_ = now;
        return now;
    }
    due_ += 1.0 / (kLogicHz * s);
    if (now - due_ > kMaxLag) due_ = now;
    return due_;
}

}  // namespace sacred::flow
