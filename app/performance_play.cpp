#include "performance_play.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "core/background.h"
#include "core/log.h"
#include "game/session.h"
#include "gfx/renderer.h"
#include "hud/item_pictures.h"
#include "model/render.h"
#include "net_play.h"
#include "platform/window.h"
#include "scene/actor_models.h"
#include "scene/actor_scene.h"
#include "scene/world_scene.h"
#include "ui/settings.h"

namespace sacred {

void PerformancePlay::open(PerformanceRun run, const UiSettings& settings, Renderer& r, NetPlay& net) {
    run.background = background_mode();
    run.test = std::getenv("SACRED_PERF_TEST") != nullptr;
    display_.set_allowed(performance_display_allowed(run));
    apply(settings);
    r.set_overlay(&display_);
    net.set_performance(&display_);
}

void PerformancePlay::apply(const UiSettings& settings) {
    display_.set_level(settings.performance_display);
    display_.set_corner(settings.performance_corner);
}

bool PerformancePlay::key(const Window& window) {
    // Its own edge, watched in every frame, with or without Ctrl: F11 alone stays whatever it is bound to.
    const bool down = window.key_down(re::perf::kKey);
    const bool pressed = down && !key_was_down_;
    key_was_down_ = down;
    return pressed && display_.key(re::perf::kKey, window.key_down(VK_CONTROL));
}

void PerformancePlay::log_fps(double now, double frame_ms, const FrameLogSources& src) {
    if (++total_frames_ <= 10) {
        window_start_ = now;
        return;
    }
    ++frames_;
    sum_ms_ += frame_ms;
    worst_ = (std::max)(worst_, frame_ms);
    if (now - window_start_ < 2.0) return;
    const double fps = frames_ / (now - window_start_);
    const scene::SceneStats& st = src.scene.stats();
    const scene::ActorSceneStats& as = src.actors.stats();
    const scene::ActorModelStats& ms = src.actor_models.stats();
    const game::Hero& h = src.session.game().hero();
    log_line(
        "Bilder/s %.1f (mittel %.2f ms, längste %.1f ms), %dx%d Zoom %.2f, Zelle %d,%d Ebene %d, Kreaturen %d "
        "gezeichnet von %zu, Objekte %d, Modelle %zu (%.1f MB, %llu geladen, %llu verschoben, %llu freigegeben), "
        "entpackte Texturen %.1f MB, Gegenstandsbilder %.1f MB, Sektoren %zu, Sprites %d; je Bild Spiel %.2f ms, "
        "Sammeln %.2f ms, Zeichnen %.2f ms, Ausgabe %.2f ms",
        fps, sum_ms_ / frames_, worst_, src.view.width, src.view.height, src.view.zoom, h.cell_x(), h.cell_y(), h.floor,
        as.creatures, src.session.population().living_creatures(), as.objects, ms.resident, ms.bytes / 1048576.0,
        static_cast<unsigned long long>(ms.loads), static_cast<unsigned long long>(ms.deferred),
        static_cast<unsigned long long>(ms.evictions), src.lookup.cached_bytes() / 1048576.0,
        src.item_pictures.cached_bytes() / 1048576.0, src.session.store().size(), st.sprites, update_ms_ / frames_,
        collect_ms_ / frames_, render_ms_ / frames_, present_ms_ / frames_);
    update_ms_ = collect_ms_ = render_ms_ = present_ms_ = 0;
    char title[200];
    std::snprintf(title, sizeof(title), "Sacred Gold (re-sacredgold), %s, %.0f Bilder/s, Zelle %d,%d", src.renderer, fps,
                  h.cell_x(), h.cell_y());
    src.window.set_title(title);
    frames_ = 0;
    sum_ms_ = 0;
    worst_ = 0;
    window_start_ = now;
}

}  // namespace sacred
