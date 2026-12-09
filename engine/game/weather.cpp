#include "game/weather.h"

#include <algorithm>
#include <cmath>

namespace sacred::game {
namespace {

constexpr double kStepsPerSecond = 3.0;  // Anlauf 3 * dt (0xAA4548)
constexpr int kStep[3] = {10, 1, 20};    // Tropfen, Nebelalpha, Flocken je Stufe

}  // namespace

Wind wind_at(int minute_of_day) {
    const int m = std::clamp(minute_of_day, 0, 1439);
    const double theta = 0.0043641417 * m;
    Wind w;
    w.cos_theta = std::cos(theta);
    w.sin_theta = std::sin(theta);
    w.k = 2.0 * std::fabs(double(m) / 1439.0 - 0.5) + 0.2;
    return w;
}

double Weather::roll_time(uint32_t shortest, uint32_t longest) {
    // kürzeste + (längste - kürzeste) / b, b ein Byte; ein Wurf 0 wäre im Original eine unendliche Zeit (hier nicht).
    const double b = double(1 + rng_.below(255));
    return double(shortest) + (double(longest) - double(shortest)) / b;
}

void Weather::enter_sector(int sector_id, const std::vector<WeatherEntry>& entries, bool dungeon) {
    const bool changed = sector_id != sector_;
    sector_ = sector_id;
    dungeon_ = dungeon;
    entries_ = entries;
    // Ereignis 1: alles Wetter blendet aus, bis ein Zeitgeber des neuen Sektors wieder anschlägt.
    if (changed && mode_ == Mode::Natural) wanted_[0] = wanted_[1] = wanted_[2] = 0;
}

void Weather::step_levels(int steps) {
    for (int s = 0; s < steps; ++s)
        for (int k = 0; k < 3; ++k) {
            if (level_[k] < wanted_[k])
                level_[k] = (std::min)(level_[k] + kStep[k], wanted_[k]);
            else if (level_[k] > wanted_[k])
                level_[k] = (std::max)(level_[k] - kStep[k], wanted_[k]);
        }
}

void Weather::update(double dt) {
    now_ += dt;
    if (mode_ == Mode::Natural) {
        for (const WeatherEntry& e : entries_) {
            Timer& t = timer_[e.type];
            if (!t.seen) {
                t.seen = true;
                t.at = now_ + roll_time(e.off_min, e.off_max);
                continue;
            }
            if (now_ < t.at) continue;
            if (!t.on) {
                const int span = int(e.highest) - int(e.lowest) + 1;
                const int value = int(e.lowest) + (span > 0 ? rng_.below(256) % span : 0);
                t.on = true;
                wanted_[e.type] = (std::min)(value * factor(e.type), e.type == 1 ? 255 : kMaxFlakes);
                t.at = now_ + roll_time(e.on_min, e.on_max);
            } else {
                t.on = false;
                wanted_[e.type] = 0;
                t.at = now_ + roll_time(e.off_min, e.off_max);
            }
        }
    }
    steps_ += dt * kStepsPerSecond;
    const int whole = int(steps_);
    steps_ -= whole;
    if (whole > 0) step_levels(whole);
}

void Weather::force(WeatherKind kind, int value) {
    mode_ = Mode::Forced;
    wanted_[0] = wanted_[1] = wanted_[2] = 0;
    const int k = int(kind);
    const int v = std::clamp(value, 0, 100);
    wanted_[k] = (std::min)(v * factor(k), kMaxFlakes);
    level_[0] = level_[1] = level_[2] = 0;
    level_[k] = wanted_[k];  // ein festes Wetter steht sofort
}

void Weather::force_none() {
    mode_ = Mode::Off;
    wanted_[0] = wanted_[1] = wanted_[2] = 0;
}

void Weather::release() {
    mode_ = Mode::Natural;
}

}  // namespace sacred::game
