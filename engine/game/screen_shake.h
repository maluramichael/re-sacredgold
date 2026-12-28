#pragma once
// The quake and the jolt of the screen (docs/game/licht-wetter-partikel.md "Quake and jolt of the screen"). Original:
// the weather's events 7 and 12 (0x419A70), their run (0x41ABA6, 0x41AC1A) and the offsets (0x419115).
//
// Whoever shakes the screen sends a value; a third of it is the amplitude in pixels. Its random numbers are its own, so
// the game runs the same with and without it.
#include <cstdint>

#include "rules/random.h"

namespace sacred::game {

class ScreenShake {
public:
    static constexpr uint32_t kRumble = 209;  // SOUND_FX_EARTHQUAKE_LOOP

    // SCREEN_QUAKE (0x81DDE0): off drops what is sent from now on, with its rumble.
    void set_enabled(bool on) { enabled_ = on; }

    // Every way about the screen's middle, falling by 10 a second. A new one replaces the running one, also a stronger
    // one. The sender is for the log: a line for each series of one sender.
    void quake(int value, const char* sender);
    // Only downwards, falling by 40 a second; meanwhile the quake moves the screen only sideways.
    void jolt(int value, const char* sender);
    // The camera shows another sector (0x6252FA).
    void end_quake() { quake_ = 0; }
    void update(double dt);

    struct Offset {
        int x = 0, y = 0;
    };
    // Rolled anew at every call: once a frame.
    Offset offset();
    // Is a rumble to be played? At most one every 0.1 to 0.35 s (0x697220).
    bool take_rumble();

    float quake_pixels() const { return quake_; }
    float jolt_pixels() const { return jolt_; }

private:
    int within(float amplitude);
    void log_sender(const char* kind, int value, const char* sender);

    rules::Random rng_{0x419A70u};
    bool enabled_ = true;
    bool rumble_ = false;
    float quake_ = 0, jolt_ = 0;
    double now_ = 0, next_rumble_ = 0;
    const char* last_sender_ = nullptr;
    double last_sent_ = 0;
};

}  // namespace sacred::game
