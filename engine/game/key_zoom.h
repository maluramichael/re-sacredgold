#pragma once
// The zoom of the keypad's plus and minus (0x60DD20, 0x628310): runs while the key is held and glides on to the next
// whole step (half, normal, double) after it.

namespace sacred::game {

enum class ZoomKey { None, Plus, Minus };  // the key that is held

class KeyZoom {
public:
    // The zoom after dt seconds. base is the zoom of a fresh game.
    double step(double zoom, double base, ZoomKey held, double dt);

private:
    int glide_ = 0;  // the way of the last key until a step is reached: -1 nearer, 1 farther
};

}  // namespace sacred::game
