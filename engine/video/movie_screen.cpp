#include "video/movie_screen.h"

#include <algorithm>

#include "platform/clock.h"
#include "platform/os.h"

#include "core/log.h"
#include "gfx/renderer.h"
#include "gfx/viewport.h"
#include "platform/window.h"

namespace sacred {

MovieScreen::MovieScreen(Renderer& r, Window& w) : r_(r), w_(w) {
    // Esc überspringt den Film und darf das Fenster nicht schließen.
    w_.set_escape_closes(false);
}

MovieScreen::~MovieScreen() {
    stop();
    if (tex_) r_.destroy_texture(tex_);
}

bool MovieScreen::start(const std::string& path, std::string* error, MovieAudio audio, double start_at) {
    stop();
    if (tex_) r_.destroy_texture(tex_);  // bis zum ersten Bild des neuen Films schwarz
    tex_ = 0;
    skipped_ = false;
    armed_ = false;
    MovieOpenOptions opt;
    opt.audio = audio;
    opt.realtime = true;
    std::string err;
    if (!player_.open(path, opt, &err)) {
        log_line("Film übersprungen: %s: %s", path.c_str(), err.c_str());
        if (error) *error = err;
        return false;
    }
    const MovieInfo& in = player_.info();
    log_line("Film: %s, %dx%d, %.2f Bilder/s, %.2f s, Ton %s", path.c_str(), in.width, in.height, in.fps, in.duration,
             in.audio ? "an" : (in.audio_note.empty() ? "aus" : in.audio_note.c_str()));
    if (start_at > 0 && !player_.seek(start_at)) log_line("Film: Spulen nach %.2f s abgelehnt", start_at);
    if (!player_.play()) {
        log_line("Film übersprungen: %s: Graph startet nicht", path.c_str());
        if (error) *error = "Graph startet nicht";
        player_.close();
        return false;
    }
    frame_ = Image();
    playing_ = true;
    return true;
}

void MovieScreen::stop() {
    const MovieSoundStats sound = player_.sound_stats();
    if (sound.measured) log_line("Filmton: %.2f s ausgegeben, Spitze %d", sound.seconds, sound.peak);
    if (playing_ || player_.is_open()) player_.close();
    playing_ = false;
}

bool MovieScreen::skip_pressed() {
    if (!input_) return false;
    // Wie das Original (0x6A11DD): Esc, Leertaste, linke und rechte Maustaste; Enter nicht.
    const bool any = w_.key_down(VK_ESCAPE) || w_.key_down(VK_SPACE) || w_.mouse_left() || w_.mouse_right() ||
                     (enter_skips_ && w_.key_down(VK_RETURN));
    if (!armed_) {
        // Erst wenn alles losgelassen ist (auch Enter eines Alt+Enter), zählt ein Druck.
        if (!any && !w_.key_down(VK_RETURN)) armed_ = true;
        return false;
    }
    return any;
}

bool MovieScreen::update() {
    if (!playing_) return false;
    if (skip_pressed()) {
        log_line("Film übersprungen bei %.2f s", player_.position());
        skipped_ = true;
        stop();
        return false;
    }
    if (player_.take_frame(frame_)) {
        if (tex_ && (tex_w_ != frame_.width || tex_h_ != frame_.height)) {
            r_.destroy_texture(tex_);
            tex_ = 0;
        }
        if (!tex_) {
            tex_ = r_.create_texture(frame_);
            tex_w_ = frame_.width;
            tex_h_ = frame_.height;
        } else {
            r_.update_texture(tex_, frame_);
        }
    }
    if (player_.finished()) {
        if (!player_.error().empty()) log_line("Film: %s", player_.error().c_str());
        stop();
        return false;
    }
    return true;
}

void draw_film(Renderer& r, TextureId tex, FilmPlacement placement) {
    int film_w = 0, film_h = 0;
    if (!r.texture_size(tex, film_w, film_h)) return;
    const RectI area = fit_letterbox(film_w, film_h, r.width(), r.height());
    if (area.empty()) return;
    RectI src{0, 0, film_w, film_h};
    RectF dst{float(area.x), float(area.y), float(area.w), float(area.h)};
    if (placement == FilmPlacement::Shifted) {
        // What lies beyond the film in the surface is black, so only the part with film is drawn.
        src = RectI{1, 33, (std::min)(film_w, 639) - 1, (std::min)(film_h, 511) - 33};
        if (src.empty()) return;
        dst.w *= float(src.w) / 638.0f;
        dst.h *= float(src.h) / 478.0f;
        // Direct3D 7 samples a pixel at its whole coordinate, our renderers half a pixel further.
        dst.x += 0.5f;
        dst.y += 0.5f;
    }
    r.set_filter(TextureFilter::Linear);
    r.draw_sprite(tex, src, dst, 0xffffffffu, BlendMode::Opaque);
}

void MovieScreen::draw() {
    if (tex_) draw_film(r_, tex_, placement_);
}

namespace {

bool skip_keys_held(Window& w) {
    return w.key_down(VK_ESCAPE) || w.key_down(VK_SPACE) || w.mouse_left() || w.mouse_right();
}

// Schwarze Bilder für seconds Sekunden. false, wenn das Fenster geschlossen wurde.
bool show_black(Renderer& r, Window& w, double seconds, bool until_released) {
    const DWORD start = tick_ms();
    while (tick_ms() - start < DWORD(seconds * 1000)) {
        if (!w.pump_messages()) return false;
        if (until_released && !skip_keys_held(w)) break;
        if (r.begin_frame(0xff000000u)) r.end_frame();
        sleep_ms(10);
    }
    return true;
}

}  // namespace

bool play_movies(Renderer& r, Window& w, const std::vector<std::string>& paths, const MovieSequenceOptions& opt) {
    MovieScreen screen(r, w);
    if (paths.empty()) return true;
    if (opt.lead_in && !show_black(r, w, 0.5, false)) return false;
    double start_at = opt.start_at;
    for (const std::string& path : paths) {
        const bool started = screen.start(path, nullptr, opt.audio, start_at);
        start_at = 0;
        if (!started) continue;
        while (true) {
            if (!w.pump_messages()) {
                screen.stop();
                return false;
            }
            if (!screen.update()) break;
            if (r.begin_frame(0xff000000u)) {
                screen.draw();
                r.end_frame();
            } else {
                sleep_ms(10);
            }
            if (opt.after_frame && !opt.after_frame(screen)) {
                screen.stop();
                return true;
            }
            sleep_ms(1);
        }
    }
    return show_black(r, w, 1.0, true);
}

}  // namespace sacred
