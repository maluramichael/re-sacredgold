#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "app.h"
#include "core/background.h"
#include "core/image.h"
#include "core/log.h"
#include "display.h"
#include "platform/args.h"
#include "platform/clock.h"
#include "platform/window.h"
#include "ui/settings.h"

namespace sacred {

Options parse_options() {
    Options o;
    for (int i = 1; i < process_argc(); ++i) {
        const std::string a = process_argv()[i];
        const bool has1 = i + 1 < process_argc();
        if (a == "-data" && has1)
            o.data_dir = process_argv()[++i];
        else if (a == "-mods" && has1)
            o.mods_dir = process_argv()[++i];
        else if (a == "-preview" && has1)
            o.preview = process_argv()[++i];
        else if (a == "-background")
            set_process_env("SACRED_BACKGROUND", "1");  // core/background.h
        else if (a == "-res" && has1)
            std::sscanf(process_argv()[++i], "%dx%d", &o.width, &o.height);
        else if (a == "-quit" && has1)
            o.quit_after = std::atof(process_argv()[++i]);
        else if (a == "-shot" && has1)
            o.shot_path = process_argv()[++i];
        else if (a == "-shot-at" && has1)
            o.shot_at = std::atof(process_argv()[++i]);
    }
    o.width = (std::max)(320, o.width);
    o.height = (std::max)(240, o.height);
    return o;
}

const char* arg_value(const char* flag) {
    for (int i = 1; i + 1 < process_argc(); ++i)
        if (std::strcmp(process_argv()[i], flag) == 0) return process_argv()[i + 1];
    return nullptr;
}

bool arg_flag(const char* flag) {
    for (int i = 1; i < process_argc(); ++i)
        if (std::strcmp(process_argv()[i], flag) == 0) return true;
    return false;
}

bool settings_file_allowed() {
    RunSwitches run;
    run.autopilot = arg_flag("-autopilot") || arg_flag("-showcase") || arg_value("-showcase-record");
    run.shot = arg_value("-shot") != nullptr;
    run.quit = arg_value("-quit") != nullptr;
    run.background = background_mode();
    run.script = arg_value("-script") != nullptr;
    run.script_input = arg_flag("-script-input");
    run.ini_given = arg_value("-ini") != nullptr;
    return settings_file_used(run);
}

bool original_mode_requested(bool check_ini) {
    if (arg_flag("-original") || arg_flag("-autopilot") || arg_flag("-showcase")) return true;
    if (!check_ini || !settings_file_allowed()) return false;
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
            sleep_ms(20);
            continue;
        }
        if (want_shot) {
            save_bmp(opt.shot_path, shot.empty() ? screen : shot);
            log_line("Bild gespeichert: %s", opt.shot_path.c_str());
            shot_done = true;
            if (opt.quit_after <= 0) break;
        }
        sleep_ms(1);
    }
    return 0;
}

}  // namespace sacred
