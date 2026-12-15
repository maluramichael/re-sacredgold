// Prüfansicht Filme (Meilenstein 12):
//   sacred.exe -preview movie [-movie <name>] [-at <sekunden>] [-mute] [-renderer d3d9|gdi] [-fullscreen]
//   sacred.exe -preview movie -movie <name> -frame <sekunden> -out <datei.bmp>
// -movie: Dateiname unter movie/ (mit oder ohne .wmv, z. B. Intro, act2, introuw), "start" (Startfolge
// wie das Original vor dem Hauptmenü: ASCARON, Verleger falls vorhanden, OEM), "all" (alle zehn Filme in
// der Reihenfolge des Spiels) oder eine Nummer 1 bis 13 des Originals (movie_table.h). Ohne -movie: Startfolge.
// -at: ab dieser Stelle (nur beim ersten Film). -mute: ohne Ton.
// -frame/-out: genau das Bild bei dieser Filmzeit ohne Fenster dekodieren und als BMP speichern.
// Esc, Leertaste, Eingabe oder Klick überspringt einen Film, Alt+Enter schaltet Vollbild. -shot/-shot-at
// (Sekunden seit dem Start der Ansicht) und -quit wie bei den anderen Ansichten.
#include "platform/os.h"

#include <cstdlib>
#include <string>
#include <vector>

#include "app.h"
#include "assets/vfs.h"
#include "core/image.h"
#include "core/log.h"
#include "display.h"
#include "gfx/renderer.h"
#include "platform/window.h"
#include "preview.h"
#include "video/movie_player.h"
#include "video/movie_screen.h"
#include "video/movie_table.h"

namespace sacred {
namespace {

std::vector<std::string> resolve_movies(const Vfs& vfs, const std::string& which) {
    auto find = [&](const std::string& rel) { return vfs.find(rel); };
    if (which.empty() || which == "start") return movie_paths(MovieCue::Startup, find);
    if (which == "all") {
        // Reihenfolge im Spiel: Logos, Intro (neues Spiel), Akte 1 bis 4, Abspann, Underworld.
        std::vector<std::string> out = movie_paths(MovieCue::Startup, find);
        for (MovieCue c : {MovieCue::Intro, MovieCue::Act1, MovieCue::Act2, MovieCue::Act3, MovieCue::Act4,
                           MovieCue::Extro, MovieCue::UnderworldIntro, MovieCue::UnderworldExtro})
            for (const std::string& p : movie_paths(c, find)) out.push_back(p);
        return out;
    }
    const int number = std::atoi(which.c_str());
    if (number >= 1 && number <= 13) return movie_paths(static_cast<MovieCue>(number), find);
    std::string name = which;
    if (const ShippedMovie* m = find_shipped_movie(which))
        name = m->file;
    else if (name.size() < 4 || _stricmp(name.c_str() + name.size() - 4, ".wmv") != 0)
        name += ".wmv";
    const std::string path = vfs.find("movie/" + name);
    if (path.empty()) return {};
    return {path};
}

int grab_single_frame(const std::string& path, double at, const char* out) {
    MoviePlayer player;
    MovieOpenOptions opt;
    opt.audio = MovieAudio::Off;
    opt.realtime = false;
    std::string err;
    if (!player.open(path, opt, &err)) {
        log_line("movie: %s nicht abspielbar: %s", path.c_str(), err.c_str());
        return 1;
    }
    Image img;
    double t = 0;
    if (!player.grab_frame_at(at, img, &t, &err)) {
        log_line("movie: kein Bild bei %.3f s: %s", at, err.c_str());
        return 1;
    }
    save_bmp(out, img);
    log_line("movie: Bild bei %.3f s (gesucht %.3f s, %dx%d) gespeichert: %s", t, at, img.width, img.height, out);
    return 0;
}

int movie_preview(const Options& opt, const Vfs& vfs) {
    const char* which = arg_value("-movie");
    const std::vector<std::string> paths = resolve_movies(vfs, which ? which : "");
    if (paths.empty()) {
        log_line("movie: kein Film gefunden für \"%s\"", which ? which : "start");
        return 1;
    }
    std::string why;
    if (!directshow_available(&why)) {
        log_line("movie: DirectShow nicht verfügbar, Filme übersprungen: %s", why.c_str());
        return 0;
    }
    const char* frame_at = arg_value("-frame");
    const char* out = arg_value("-out");
    if (frame_at && out) return grab_single_frame(paths.front(), std::atof(frame_at), out);

    const char* at = arg_value("-at");
    Window window("Sacred (re-sacredgold) - Filme", opt.width, opt.height);
    DisplayControl display(opt);
    std::unique_ptr<Renderer> r = display.open(window);
    Clock clock;
    bool shot_done = false;
    MovieSequenceOptions seq;
    seq.audio = arg_flag("-mute") ? MovieAudio::Off : MovieAudio::Device;
    seq.start_at = at ? std::atof(at) : 0;
    seq.after_frame = [&](MovieScreen& screen) {
        display.handle_toggle(window, *r);
        const double now = clock.seconds();
        if (opt.quit_after > 0 && now > opt.quit_after) return false;
        if (opt.shot_path.empty() || shot_done || now < opt.shot_at) return true;
        // Dasselbe Bild noch einmal zeichnen und dabei auslesen.
        Image shot;
        if (r->begin_frame(0xff000000u)) {
            screen.draw();
            r->end_frame(&shot);
        }
        if (shot.empty()) {
            log_line("movie: Bild ließ sich nicht auslesen");
        } else {
            save_bmp(opt.shot_path, shot);
            log_line("Bild gespeichert: %s (%dx%d, Film bei %.2f s)", opt.shot_path.c_str(), shot.width, shot.height,
                     screen.position());
        }
        shot_done = true;
        return opt.quit_after > 0;
    };
    play_movies(*r, window, paths, seq);
    return 0;
}

}  // namespace

SACRED_PREVIEW("movie",
               "Filme aus movie/*.wmv über DirectShow (-movie <name>|start|all|1..13, -at, -mute, -frame/-out)",
               movie_preview);

}  // namespace sacred
