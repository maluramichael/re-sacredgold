// The performance display (anvil re/perf.h): settings, menu rows, the runs that never show it, and that the renderers
// draw it over the shown picture but never into a captured one.
#include <algorithm>
#include <memory>
#include <string>

#include "check.h"
#include "core/image.h"
#include "core/performance_display.h"
#include "gfx/renderer.h"
#include "gfx/soft_renderer.h"
#include "platform/window.h"
#include "re/perf.h"
#include "ui/internal_menu.h"
#include "ui/settings.h"

using namespace sacred;
using sacred::test::check;

SACRED_TEST(performance_display_settings) {
    const UiSettings defaults = parse_settings("");
    check(defaults.performance_display == re::perf::Level::Off, "off by default");
    check(defaults.performance_corner == re::perf::Corner::TopRight, "top right by default");
    UiSettings s;
    s.performance_display = re::perf::Level::Detailed;
    s.performance_corner = re::perf::Corner::BottomLeft;
    check(parse_settings(format_settings(s)) == s, "ini round trip");
    check(InternalMenu::label_of(MenuLanguage::German, "performance_display") == "Leistungsanzeige", "menu label");
    int rows = 0;
    for (const auto& e : InternalMenu::entries())
        if (std::string(e.id) == re::perf::kLevelKey || std::string(e.id) == re::perf::kCornerKey) ++rows;
    check(rows == 2, "two rows in the F10 menu");
}

SACRED_TEST(performance_display_allowed) {
    const PerformanceRun play;
    check(performance_display_allowed(play), "a normal start");
    PerformanceRun r = play;
    r.autopilot = true;
    check(!performance_display_allowed(r), "never under the autopilot or in its recordings");
    r = play;
    r.shot = true;
    check(!performance_display_allowed(r), "never in a -shot run");
    r = play;
    r.script = true;
    check(!performance_display_allowed(r), "never under a test script");
    r = play;
    r.background = true;
    check(!performance_display_allowed(r), "never in a hidden run");
    r.test = true;
    check(performance_display_allowed(r), "except in the test of the display itself");
}

SACRED_TEST(performance_display_not_in_captures) {
    re::perf::Display perf;
    perf.set_level(re::perf::Level::Small);
    constexpr bool kVisible = false;
    Window window("sacred_test performance", 320, 240, kVisible);
    DisplaySettings s;
    s.width = 320;
    s.height = 240;
    s.vsync = false;
    constexpr uint32_t kGround = 0xff204060u;
    const auto frame = [&](Renderer& r) {
        Image capture;
        r.set_overlay(&perf);
        check(r.begin_frame(kGround), std::string(r.name()) + ": begin_frame");
        r.end_frame(&capture);
        bool clean = !capture.empty();
        for (const uint32_t p : capture.pixels) clean = clean && p == kGround;
        check(clean, std::string(r.name()) + ": the captured picture does not hold the display");
    };
    const std::unique_ptr<Renderer> gdi = create_gdi_renderer(window, s);
    frame(*gdi);
    const Image& shown = static_cast<SoftRenderer&>(*gdi).target();
    bool drawn = false;
    for (const uint32_t p : shown.pixels) drawn = drawn || p != kGround;
    check(drawn, "GDI: the presented picture holds the display");
    std::string why;
    if (const std::unique_ptr<Renderer> d3d =
            hardware_renderer_available() ? create_hardware_renderer(window, s, &why) : nullptr) {
        frame(*d3d);
        frame(*d3d);  // the second scene of the first frame must leave the renderer usable
        if (std::string(d3d->name()) == "Metal") {  // a frame without raster keeps the target as it was shown
            Image kept;
            d3d->set_raster(false);
            check(d3d->begin_frame(kGround), "Metal: begin_frame without raster");
            d3d->end_frame(&kept);
            d3d->set_raster(true);
            check(std::any_of(kept.pixels.begin(), kept.pixels.end(), [](uint32_t p) { return p != 0xff204060u; }),
                  "Metal: the presented picture holds the display");
        }
    }
}
