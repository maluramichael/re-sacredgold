#include "input_frame.h"

#include <string>

#include "gfx/viewport.h"

namespace sacred {
namespace {

void read_keys(const InputSources& from, KeyEdges& keys, UiInput& in) {
    Window& window = from.window;
    const flow::ScriptFrame& sf = from.script;
    const bool manual = from.manual;
    const bool k_up = keys.edge(window, VK_UP), k_down = keys.edge(window, VK_DOWN);
    const bool k_left = keys.edge(window, VK_LEFT), k_right = keys.edge(window, VK_RIGHT);
    const bool k_enter = keys.edge(window, VK_RETURN), k_esc = keys.edge(window, VK_ESCAPE);
    in.key_up = sf.up || (manual && k_up);
    in.key_down = sf.down || (manual && k_down);
    in.key_left = sf.left_key || (manual && k_left);
    in.key_right = sf.right_key || (manual && k_right);
    in.key_enter = sf.enter || (manual && k_enter);
    in.key_escape = sf.esc || (manual && k_esc);
    // Input fields (hero name, chat, game search): typed characters, backspace and delete with key repeat.
    const std::string typed = window.take_typed();
    in.key_backspace = sf.backspace || (manual && keys.repeat(window, VK_BACK));
    in.key_delete = sf.del || (manual && keys.repeat(window, VK_DELETE));
    in.typed = (manual ? typed : std::string()) + sf.typed;
}

}  // namespace

void InputReader::read_mouse(const InputSources& from, UiInput& in) {
    const Window& window = from.window;
    const flow::ScriptFrame& sf = from.script;
    bool mouse = false;
    if (sf.pointer) {
        in.mouse_x = sf.mouse_x;
        in.mouse_y = sf.mouse_y;
        mouse = sf.left;
    } else if (from.manual && window.mouse_seen()) {
        in.mouse_x = pointer_in_picture(window.mouse_x(), window.width(), from.renderer.width());
        in.mouse_y = pointer_in_picture(window.mouse_y(), window.height(), from.renderer.height());
    }
    if (from.manual) mouse = mouse || window.mouse_left();
    in.mouse_down = mouse;
    in.mouse_pressed = mouse && !prev_mouse_;
    in.mouse_released = !mouse && prev_mouse_;
    prev_mouse_ = mouse;
}

FrameInput InputReader::read(const InputSources& from, KeyEdges& keys, double dt) {
    FrameInput frame;
    frame.shift = from.script.shift || (from.manual && from.window.key_down(VK_SHIFT));
    frame.ctrl = from.manual && from.window.key_down(VK_CONTROL);
    frame.ui.dt = dt;
    read_mouse(from, frame.ui);
    read_keys(from, keys, frame.ui);
    return frame;
}

}  // namespace sacred
