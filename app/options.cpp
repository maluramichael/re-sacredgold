#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "app.h"
#include "core/image.h"
#include "core/log.h"
#include "platform/window.h"

namespace sacred {

Options parse_options() {
    Options o;
    for (int i = 1; i < __argc; ++i) {
        const std::string a = __argv[i];
        const bool has1 = i + 1 < __argc;
        if (a == "-data" && has1) o.data_dir = __argv[++i];
        else if (a == "-mods" && has1) o.mods_dir = __argv[++i];
        else if (a == "-preview" && has1) o.preview = __argv[++i];
        else if (a == "-res" && has1) std::sscanf(__argv[++i], "%dx%d", &o.width, &o.height);
        else if (a == "-quit" && has1) o.quit_after = std::atof(__argv[++i]);
        else if (a == "-shot" && has1) o.shot_path = __argv[++i];
        else if (a == "-shot-at" && has1) o.shot_at = std::atof(__argv[++i]);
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

int run_image_view(const Options& opt, const char* title, const std::function<bool(Image&, Window&, double)>& frame) {
    Image screen(opt.width, opt.height, 0xff000000u);
    Window window(title, opt.width, opt.height);
    Clock clock;
    double last = 0;
    bool shot_done = false;
    while (window.pump_messages()) {
        const double now = clock.seconds();
        if (opt.quit_after > 0 && now > opt.quit_after) break;
        const double dt = (std::min)(0.1, now - last);
        last = now;
        if (!frame(screen, window, dt)) break;
        window.present(screen);
        if (!opt.shot_path.empty() && !shot_done && now >= opt.shot_at) {
            save_bmp(opt.shot_path, screen);
            log_line("Bild gespeichert: %s", opt.shot_path.c_str());
            shot_done = true;
            if (opt.quit_after <= 0) break;
        }
        Sleep(1);
    }
    return 0;
}

}  // namespace sacred
