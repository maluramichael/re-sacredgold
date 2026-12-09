#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "app.h"
#include "core/image.h"
#include "core/log.h"
#include "display.h"
#include "platform/window.h"
#include "ui/settings.h"

namespace sacred {

Options parse_options() {
    Options o;
    for (int i = 1; i < __argc; ++i) {
        const std::string a = __argv[i];
        const bool has1 = i + 1 < __argc;
        if (a == "-data" && has1)
            o.data_dir = __argv[++i];
        else if (a == "-mods" && has1)
            o.mods_dir = __argv[++i];
        else if (a == "-preview" && has1)
            o.preview = __argv[++i];
        else if (a == "-background")
            _putenv("SACRED_BACKGROUND=1");  // core/background.h
        else if (a == "-res" && has1)
            std::sscanf(__argv[++i], "%dx%d", &o.width, &o.height);
        else if (a == "-quit" && has1)
            o.quit_after = std::atof(__argv[++i]);
        else if (a == "-shot" && has1)
            o.shot_path = __argv[++i];
        else if (a == "-shot-at" && has1)
            o.shot_at = std::atof(__argv[++i]);
    }
    o.width = (std::max)(320, o.width);
    o.height = (std::max)(240, o.height);
    return o;
}

const char* arg_value(const char* flag) {
    for (int i = 1; i + 1 < __argc; ++i)
        if (std::strcmp(__argv[i], flag) == 0) return __argv[i + 1];
    return nullptr;
}

bool arg_flag(const char* flag) {
    for (int i = 1; i < __argc; ++i)
        if (std::strcmp(__argv[i], flag) == 0) return true;
    return false;
}

bool original_mode_requested(bool check_ini) {
    if (arg_flag("-original") || arg_flag("-autopilot") || arg_flag("-showcase")) return true;
    if (!check_ini) return false;
    UiSettings s;
    const char* ini = arg_value("-ini");
    return load_settings(ini ? ini : default_settings_path(), &s) && s.original_mode;
}

int run_image_view(const Options& opt, const char* title, const std::function<bool(Image&, Window&, double)>& frame) {
    Image screen(opt.width, opt.height, 0xff000000u);
    Window window(title, opt.width, opt.height);
    // Ausgabe über den Renderer (engine/gfx): Direct3D 9 oder GDI, Alt+Enter schaltet ins Vollbild.
    DisplayControl display(opt);
    std::unique_ptr<Renderer> renderer = display.open(window);
    Clock clock;
    double last = 0;
    bool shot_done = false;
    while (window.pump_messages()) {
        const double now = clock.seconds();
        if (opt.quit_after > 0 && now > opt.quit_after) break;
        const double dt = (std::min)(0.1, now - last);
        last = now;
        if (!frame(screen, window, dt)) break;
        display.handle_toggle(window, *renderer);
        const bool want_shot = !opt.shot_path.empty() && !shot_done && now >= opt.shot_at;
        Image shot;
        if (renderer->begin_frame(0xff000000u)) {
            renderer->present_image(screen);
            renderer->end_frame(want_shot ? &shot : nullptr);
        } else {
            Sleep(20);
            continue;
        }
        if (want_shot) {
            save_bmp(opt.shot_path, shot.empty() ? screen : shot);
            log_line("Bild gespeichert: %s", opt.shot_path.c_str());
            shot_done = true;
            if (opt.quit_after <= 0) break;
        }
        Sleep(1);
    }
    return 0;
}

}  // namespace sacred
