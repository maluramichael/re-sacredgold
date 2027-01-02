#pragma once
// The performance side of the running game: the display over the shown picture (core/performance_display.h, Ctrl+F11)
// and the frame rate line that goes into the log and the window title every two seconds.
#include <re/perf.h>

#include "core/performance_display.h"

namespace sacred {

class NetPlay;
class Renderer;
class TextureLookup;
class Window;
struct UiSettings;

namespace game {
class GameSession;
struct View;
}  // namespace game
namespace hud {
class ItemPictures;
}
namespace scene {
class ActorModels;
class ActorScene;
class WorldScene;
}  // namespace scene

// What the frame rate line reads from the running game.
struct FrameLogSources {
    const game::View& view;
    game::GameSession& session;
    const scene::WorldScene& scene;
    const scene::ActorScene& actors;
    const scene::ActorModels& actor_models;
    const TextureLookup& lookup;
    const hud::ItemPictures& item_pictures;
    Window& window;
    const char* renderer;
};

class PerformancePlay {
public:
    // Hands the display to the renderer and the net, which keep a pointer to it. `run` says what kind of run this is.
    void open(PerformanceRun run, const UiSettings& settings, Renderer& r, NetPlay& net);
    void apply(const UiSettings& settings);
    // Call in every frame. true: Ctrl+F11 changed the level, the shell takes it into the settings.
    bool key(const Window& window);
    // Ctrl+F of the original layout: the next level. true: it changed.
    bool next_level() {
        constexpr bool kCtrl = true;
        return display_.key(re::perf::kKey, kCtrl);
    }
    re::perf::Level level() const { return display_.level(); }

    void add_update(double ms) { update_ms_ += ms; }
    void add_collect(double ms) { collect_ms_ += ms; }
    void add_render(double ms) { render_ms_ += ms; }
    void add_present(double ms) { present_ms_ += ms; }
    // Only frames of the running game count: every other state starts the window anew.
    void restart_window() { total_frames_ = 0; }
    void log_fps(double now, double frame_ms, const FrameLogSources& src);

private:
    re::perf::Display display_;  // frames per second and latency over the shown picture
    bool key_was_down_ = false;
    int frames_ = 0, total_frames_ = 0;
    double window_start_ = 0, worst_ = 0, sum_ms_ = 0;
    double update_ms_ = 0, collect_ms_ = 0, render_ms_ = 0, present_ms_ = 0;  // per measuring window
};

}  // namespace sacred
