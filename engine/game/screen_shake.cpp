#include "game/screen_shake.h"

#include <algorithm>
#include <cstring>

#include "core/log.h"

namespace sacred::game {

namespace {

constexpr float kQuakeFall = 10.0f, kJoltFall = 40.0f;  // pixels a second (0x89076C, 0x890974)
constexpr double kSeries = 1.0;                         // events of one sender within this are one line of the log

float pixels(int value) {
    return static_cast<float>(std::clamp(value, 0, 100)) / 3.0f;
}

}  // namespace

void ScreenShake::quake(int value, const char* sender) {
    if (!enabled_) return;
    quake_ = pixels(value);
    if (value <= 0) return;
    rumble_ = true;
    log_sender("quake", value, sender);
}

void ScreenShake::jolt(int value, const char* sender) {
    if (!enabled_) return;
    jolt_ = pixels(value);
    log_sender("jolt", value, sender);
}

void ScreenShake::log_sender(const char* kind, int value, const char* sender) {
    const bool running = last_sender_ && std::strcmp(last_sender_, sender) == 0 && now_ - last_sent_ < kSeries;
    if (!running) log_line("screen %s %d: %s", kind, value, sender);
    last_sender_ = sender;
    last_sent_ = now_;
}

void ScreenShake::update(double dt) {
    now_ += dt;
    quake_ = (std::max)(0.0f, quake_ - kQuakeFall * static_cast<float>(dt));
    jolt_ = (std::max)(0.0f, jolt_ - kJoltFall * static_cast<float>(dt));
}

int ScreenShake::within(float amplitude) {
    const float share = static_cast<float>(rng_.next()) / static_cast<float>(rules::Random::kMax);
    return static_cast<int>((share * 2.0f - 1.0f) * amplitude);
}

ScreenShake::Offset ScreenShake::offset() {
    Offset o;
    if (quake_ > 0) {
        o.x = within(quake_);
        o.y = within(quake_);
    }
    if (jolt_ > 0) o.y = static_cast<int>(jolt_);
    return o;
}

bool ScreenShake::take_rumble() {
    const bool play = rumble_ && now_ >= next_rumble_;
    rumble_ = false;
    if (play) next_rumble_ = now_ + 0.1 + 0.25 * rng_.next() / rules::Random::kMax;
    return play;
}

}  // namespace sacred::game
