// The input of one frame of the main loop: key edges of the window and the UiInput built from them.
#pragma once

#include <cstdint>

#include "flow/script.h"
#include "gfx/renderer.h"
#include "platform/clock.h"
#include "platform/key_repeat.h"
#include "platform/window.h"
#include "ui/ui.h"

namespace sacred {

struct KeyEdges {
    bool prev[256] = {};
    bool edge(const Window& w, int vk) {
        const bool now = w.key_down(vk);
        const bool e = now && !prev[vk & 0xff];
        prev[vk & 0xff] = now;
        return e;
    }
    // Edge with key repeat while held, for backspace and delete in the name field.
    KeyRepeat repeats[256] = {};
    bool repeat(const Window& w, int vk) {
        KeyRepeat& key = repeats[vk & 0xff];
        if (edge(w, vk)) {
            key.press(tick_ms());
            return true;
        }
        return w.key_down(vk) && key.due(tick_ms());
    }
};

// Where the input of a frame comes from.
struct InputSources {
    Window& window;
    const Renderer& renderer;         // the pointer is given in pixels of its picture
    const flow::ScriptFrame& script;  // of a test script or the autopilot, empty without one
    bool manual;                      // mouse and keys of the window count
};

struct FrameInput {
    UiInput ui;
    bool shift = false;  // shift held: the hero walks
    bool ctrl = false;   // ctrl held: a click strikes from the spot
};

class InputReader {
public:
    // Reads the window once: edges are against the call before. The script's values come on top of the window's.
    FrameInput read(const InputSources& from, KeyEdges& keys, double dt);

private:
    void read_mouse(const InputSources& from, UiInput& in);

    bool prev_mouse_ = false;
};

}  // namespace sacred
