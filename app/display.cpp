#include "display.h"
#include "core/background.h"

#include <cstdlib>

#include "app.h"
#include "core/log.h"
#include "platform/window.h"

namespace sacred {

DisplayControl::DisplayControl(const Options& opt) {
    kind_ = parse_renderer_kind(arg_value("-renderer"));
    exclusive_ = arg_flag("-exclusive");
    const char* vs = arg_value("-vsync");
    windowed_.mode = WindowMode::Windowed;
    windowed_.width = opt.width;
    windowed_.height = opt.height;
    windowed_.vsync = vs ? std::atoi(vs) != 0 : true;
    initial_ = windowed_;
    if (arg_flag("-fullscreen") || exclusive_)
        initial_.mode = exclusive_ ? WindowMode::Exclusive : WindowMode::Borderless;
    // Hintergrundmodus: nie Vollbild, das würde den Vordergrund übernehmen (core/background.h).
    if (background_mode()) {
        exclusive_ = false;
        initial_.mode = WindowMode::Windowed;
    }
}

std::unique_ptr<Renderer> DisplayControl::open(Window& window) const {
    std::unique_ptr<Renderer> r = create_renderer(kind_, window, initial_);
    log_line("Renderer: %s, %s %dx%d", r->name(), window_mode_name(r->display().mode), r->width(), r->height());
    return r;
}

bool DisplayControl::handle_toggle(Window& window, Renderer& r) {
    if (!window.take_fullscreen_toggle()) return false;
    if (background_mode()) return false;  // im Hintergrundmodus kein Vollbild (core/background.h)
    toggle(r);
    return true;
}

void DisplayControl::toggle(Renderer& r) {
    DisplaySettings s = r.display();
    if (s.mode == WindowMode::Windowed) {
        windowed_ = s;
        s.mode = exclusive_ ? WindowMode::Exclusive : WindowMode::Borderless;
    } else {
        const bool vsync = s.vsync;
        s = windowed_;
        s.vsync = vsync;
    }
    r.apply_display(s);
}

void DisplayControl::set_initial(const DisplaySettings& s) {
    initial_ = s;
    if (s.mode == WindowMode::Windowed)
        windowed_ = s;
    else {
        windowed_.width = s.width;
        windowed_.height = s.height;
        windowed_.vsync = s.vsync;
    }
    exclusive_ = s.mode == WindowMode::Exclusive;
    if (background_mode()) {  // nie Vollbild im Hintergrundmodus (core/background.h)
        initial_.mode = WindowMode::Windowed;
        exclusive_ = false;
    }
}

bool DisplayControl::apply(Renderer& r, const DisplaySettings& in) {
    DisplaySettings s = in;
    if (background_mode()) s.mode = WindowMode::Windowed;  // core/background.h
    windowed_.mode = WindowMode::Windowed;
    windowed_.width = s.width;
    windowed_.height = s.height;
    windowed_.vsync = s.vsync;
    if (s.mode != WindowMode::Windowed) exclusive_ = s.mode == WindowMode::Exclusive;
    return r.apply_display(s);
}

void DisplayControl::set_windowed_size(Renderer& r, int w, int h) {
    windowed_.width = w;
    windowed_.height = h;
    DisplaySettings s = r.display();
    if (s.mode == WindowMode::Borderless) s.mode = WindowMode::Windowed;  // randlos hat immer Monitorgröße
    s.width = w;
    s.height = h;
    r.apply_display(s);
}

}  // namespace sacred
