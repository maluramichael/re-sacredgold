// Filme (engine/video): Tabelle des Originals, alle zehn WMV öffnen (Windows: DirectShow, sonst FFmpeg), Bilder an
// festen Stellen abgreifen, Wiedergabe nach der Uhr. Fehlen DirectShow, FFmpeg oder ein Codec, werden die Fälle mit
// Meldung übersprungen statt zu scheitern (XP ohne Windows Media Player 9).
#ifdef _WIN32
#include <windows.h>
#else
#include <ctime>
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "check.h"
#include "core/file.h"
#include "core/image.h"
#include "platform/clock.h"
#include "video/movie_player.h"
#include "video/movie_table.h"

namespace sacred::test {
namespace {

std::string movie_file(const std::string& game_dir, const char* name) {
    return path_join(path_join(game_dir, "movie"), name);
}

bool has_player() {
    std::string why;
    if (movies_available(&why)) return true;
    std::printf("übersprungen: Filme nicht abspielbar (%s)\n", why.c_str());
    return false;
}

// Fehler beim Öffnen, die an fehlenden Komponenten liegen (Codec, ASF-Leser, qedit), nicht am Code.
bool missing_component(const std::string& err) {
    return err.find("kein Decoder") != std::string::npos || err.find("fehlt") != std::string::npos ||
           err.find("kein Leser") != std::string::npos;
}

// CPU time of this thread (POSIX: of the process; std::clock counts wall time with MSVC).
double cpu_seconds() {
#ifdef _WIN32
    FILETIME created, exited, kernel, user;
    if (!GetThreadTimes(GetCurrentThread(), &created, &exited, &kernel, &user)) return 0;
    const auto ticks = [](const FILETIME& f) {
        return double(f.dwHighDateTime) * 4294967296.0 + double(f.dwLowDateTime);
    };
    return (ticks(kernel) + ticks(user)) * 1e-7;
#else
    return double(std::clock()) / CLOCKS_PER_SEC;
#endif
}

// A film only plays in time when its threads get the CPU. Spins for half a second: on a free machine that is all
// CPU time, less means other work competes for the cores. Asked only after a timing limit failed.
bool machine_saturated() {
    const double wall = now_seconds(), cpu = cpu_seconds();
    while (now_seconds() - wall < 0.5) {
    }
    return cpu_seconds() - cpu < 0.9 * (now_seconds() - wall);
}

// holds: true under any load; timely: the limits of a playback that kept up, not judged on a saturated machine.
void check_playback(bool holds, bool timely, const char* what) {
    if (!timely && machine_saturated()) {
        std::printf("übersprungen: Zeitgrenzen, Maschine ausgelastet: %s\n", what);
        check(holds, what);
        return;
    }
    check(holds && timely, what);
}

struct LumaStats {
    double mean = 0;
    double sd = 0;
};

// Helligkeit nach ITU-R BT.601 (wie PIL "L"), damit die Werte mit den ffprobe/ffmpeg-Messungen vergleichbar sind.
LumaStats luma_stats(const Image& img) {
    double sum = 0, sq = 0;
    for (uint32_t p : img.pixels) {
        const double y =
            (double((p >> 16) & 0xff) * 299 + double((p >> 8) & 0xff) * 587 + double(p & 0xff) * 114) / 1000;
        sum += y;
        sq += y * y;
    }
    LumaStats s;
    const double n = double(img.pixels.size());
    if (n <= 0) return s;
    s.mean = sum / n;
    s.sd = std::sqrt((std::max)(0.0, sq / n - s.mean * s.mean));
    return s;
}

}  // namespace

SACRED_TEST(video_skip_intro_cues) {
    // "Intro-Filme überspringen": Logos (13), Intro (1) und Unterwelt-Intro (12) fallen weg, Kapitelfilme und
    // Abspänne bleiben.
    check(without_intro_cues({13}).empty(), "video: Logos fallen weg");
    check(without_intro_cues({1}).empty() && without_intro_cues({12}).empty(), "video: beide Intros fallen weg");
    check(without_intro_cues({1, 3, 2, 11, 12}) == std::vector<int>({3, 2, 11}),
          "video: Kapitelfilme und Abspänne bleiben");
}

SACRED_TEST_DATA(video_table) {
    // Nummern des Originals (Sprungtabelle 0x6A1F48, Namenstabelle 0x9DFED0).
    check(movie_names(MovieCue::Intro) == std::vector<std::string>{"INTRO.WMV"}, "video: 1 = INTRO.WMV");
    check(movie_names(MovieCue::Extro) == std::vector<std::string>{"EXTRO.WMV"}, "video: 2 = EXTRO.WMV");
    check(movie_names(MovieCue::Act1) == std::vector<std::string>{"act1.WMV"}, "video: 3 = act1.WMV");
    check(movie_names(MovieCue::Act8) == std::vector<std::string>{"act8.WMV"}, "video: 10 = act8.WMV");
    check(movie_names(MovieCue::UnderworldExtro) == std::vector<std::string>{"EXTROUW.WMV"}, "video: 11 = EXTROUW.WMV");
    check(movie_names(MovieCue::UnderworldIntro) == std::vector<std::string>{"INTROUW.WMV"}, "video: 12 = INTROUW.WMV");
    check(movie_names(MovieCue::Startup).size() == 4, "video: 13 = ASCARON, Take2, PUBLISHER, OEM");
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): absichtlich eine unbekannte Nummer
    check(movie_names(static_cast<MovieCue>(14)).empty(), "video: 14 unbekannt");

    auto find = [&](const std::string& rel) {
        const std::string p = path_join(game_dir, rel);
        return file_exists(p) ? p : std::string();
    };
    const std::vector<std::string> start = movie_paths(MovieCue::Startup, find);
    check(
        start.size() == 2 && start[0].find("ASCARON") != std::string::npos && start[1].find("OEM") != std::string::npos,
        "video: Startfolge der GOG-Fassung = ASCARON, OEM (Verleger fehlt), " + std::to_string(start.size()) +
            " Filme");
    check(movie_paths(MovieCue::Act5, find).empty(), "video: act5 fehlt in der GOG-Fassung und fällt still weg");
    int present = 0;
    for (const ShippedMovie& m : shipped_movies()) present += file_exists(movie_file(game_dir, m.file)) ? 1 : 0;
    check(present == 10, "video: alle 10 Filme vorhanden (" + std::to_string(present) + ")");
    check(find_shipped_movie("INTRO") && find_shipped_movie("act2.WMV") && !find_shipped_movie("act5"),
          "video: Suche nach Namen ohne Groß-/Kleinschreibung");
}

SACRED_TEST_DATA(video_open_all) {
    if (!has_player()) return;
    int opened = 0, skipped = 0;
    const uint32_t t0 = tick_ms();
    for (const ShippedMovie& m : shipped_movies()) {
        MoviePlayer p;
        MovieOpenOptions opt;
        opt.audio = MovieAudio::Decode;
        opt.realtime = false;
        std::string err;
        const std::string name = m.file;
        if (!p.open(movie_file(game_dir, m.file), opt, &err)) {
            if (missing_component(err)) {
                std::printf("übersprungen: %s: %s\n", m.file, err.c_str());
                ++skipped;
            } else {
                check(false, "video: " + name + " öffnen: " + err);
            }
            continue;
        }
        ++opened;
        const MovieInfo& in = p.info();
        char buf[200];
        std::snprintf(buf, sizeof(buf), "video: %s %.3f s (ASF-Kopf %.3f), %dx%d, %.2f Bilder/s", m.file, in.duration,
                      m.duration, in.width, in.height, in.fps);
        check(std::fabs(in.duration - m.duration) < 0.1 && in.width == 640 && in.height == 480 &&
                  std::fabs(in.fps - m.fps) < 0.5,
              buf);
        if (in.audio) {
            std::snprintf(buf, sizeof(buf), "video: %s Ton %s dekodiert: %d Hz, %d Kanäle", m.file,
                          m.wma_pro ? "WMA Pro" : "WMA 2", in.audio_rate, in.audio_channels);
            check(in.audio_rate == m.audio_rate && in.audio_channels == 2, buf);
        } else {
            std::printf("übersprungen: %s Ton: %s\n", m.file, in.audio_note.c_str());
        }
    }
    std::printf("video: %d Filme geöffnet, %d übersprungen, %lu ms\n", opened, skipped,
                static_cast<unsigned long>(tick_ms() - t0));
}

SACRED_TEST_DATA(video_frames) {
    if (!has_player()) return;
    // Stellen mit Bildinhalt; Bezugswerte (mittlere Helligkeit BT.601) aus ffmpeg 7.1.1 am selben Bild
    // ("-ss <t> -frames:v 1", 05.12.2026). Am Bild Intro 30 s zusätzlich Pixel für Pixel verglichen:
    // mittlere Abweichung 0,06 / 1,34 / 0,06 je Kanal (docs/module-video.md).
    struct Probe {
        const char* file;
        double t;
        double ref_mean;
    };
    const Probe probes[] = {
        {"Intro.wmv", 30, 61.3}, {"Intro.wmv", 90, 69.3},   {"Extro.wmv", 60, 125.0},  {"act1.wmv", 3, 63.9},
        {"act2.wmv", 5, 66.3},   {"act3.wmv", 13, 75.2},    {"act4.wmv", 13, 74.7},    {"ascaron.wmv", 10, 165.6},
        {"oem.wmv", 4, 67.1},    {"introuw.wmv", 35, 82.9}, {"extrouw.wmv", 17, 60.8},
    };
    const uint32_t t0 = tick_ms();
    std::string last_file;
    MoviePlayer p;
    bool usable = false;
    for (const Probe& pr : probes) {
        if (last_file != pr.file) {
            last_file = pr.file;
            MovieOpenOptions opt;
            opt.audio = MovieAudio::Off;
            opt.realtime = false;
            std::string err;
            usable = p.open(movie_file(game_dir, pr.file), opt, &err);
            if (!usable) {
                std::printf("übersprungen: %s: %s\n", pr.file, err.c_str());
                if (!missing_component(err)) check(false, std::string("video: ") + pr.file + " öffnen: " + err);
                continue;
            }
        }
        if (!usable) continue;
        Image img;
        double ft = -1;
        std::string err;
        const bool ok = p.grab_frame_at(pr.t, img, &ft, &err);
        char buf[200];
        if (!ok) {
            std::snprintf(buf, sizeof(buf), "video: %s Bild bei %.1f s: %s", pr.file, pr.t, err.c_str());
            check(false, buf);
            continue;
        }
        const LumaStats s = luma_stats(img);
        std::snprintf(buf, sizeof(buf),
                      "video: %s Bild bei %.3f s (gesucht %.1f), Helligkeit %.1f (ffmpeg %.1f), Streuung %.1f", pr.file,
                      ft, pr.t, s.mean, pr.ref_mean, s.sd);
        check(img.width == 640 && img.height == 480 && std::fabs(ft - pr.t) < 0.05 && s.mean > 15 && s.sd > 10 &&
                  std::fabs(s.mean - pr.ref_mean) < 3,
              buf);
    }
    std::printf("video: %zu Bilder in %lu ms\n", sizeof(probes) / sizeof(probes[0]),
                static_cast<unsigned long>(tick_ms() - t0));
}

SACRED_TEST_DATA(video_realtime) {
    if (!has_player()) return;
    // Wiedergabe nach der Uhr: ohne Ton (Systemuhr) und mit Ton (Uhr des Audio-Renderers).
    for (int pass = 0; pass < 2; ++pass) {
        const bool with_audio = pass == 1;
        // Beide Dateien haben in den ersten 3 s alle Bilder (act2, Extro, introuw nicht: dort fehlen
        // Bilder in der Datei, act2 springt von 0,00 auf 0,76 s; ffprobe 05.12.2026).
        const char* file = with_audio ? "act3.wmv" : "ascaron.wmv";
        MoviePlayer p;
        MovieOpenOptions opt;
        opt.audio = with_audio ? MovieAudio::Device : MovieAudio::Off;
        opt.realtime = true;
        std::string err;
        if (!p.open(movie_file(game_dir, file), opt, &err)) {
            std::printf("übersprungen: %s: %s\n", file, err.c_str());
            if (!missing_component(err)) check(false, std::string("video: ") + file + " öffnen: " + err);
            continue;
        }
        if (with_audio && !p.info().audio) {
            std::printf("übersprungen: Ton über das Gerät: %s\n", p.info().audio_note.c_str());
            continue;
        }
        Image img;
        int frames = 0, off_sync = 0;
        double last_t = -1;
        bool ordered = true;
        const double start = now_seconds();
        p.play();
        double wall = 0;
        while (wall < 3.0) {
            double t = 0;
            if (p.take_frame(img, &t)) {
                ++frames;
                // Bild nicht vor seiner Zeit und höchstens gut zwei Bilddauern hinter der Uhr.
                const double lag = p.position() - t;
                if (lag < -0.01 || lag > 0.09) ++off_sync;
                if (t < last_t) ordered = false;
                last_t = t;
            }
            sleep_ms(5);
            wall = now_seconds() - start;
        }
        const double pos = p.position();
        p.close();
        char buf[200];
        std::snprintf(buf, sizeof(buf),
                      "video: %s %s: nach %.2f s Uhr Film bei %.2f s, %d Bilder, letztes %.2f s, %d nicht synchron",
                      file, with_audio ? "mit Ton" : "ohne Ton", wall, pos, frames, last_t, off_sync);
        // 3 s Wanduhr; der Anlauf des Graphen kostet ohne Ton 0,1 s, mit Ton 0,4 bis 0,6 s (gemessen). Bilder:
        // 25 je Filmsekunde, die ersten 0,8 s dürfen im Anlauf fehlen.
        check_playback(pos <= wall + 0.1 && frames <= int(25 * pos) + 2 && ordered && last_t <= pos + 0.01,
                       pos > 2.0 && frames >= int(25 * (pos - 0.8)) && off_sync <= 2, buf);
    }
}

SACRED_TEST_DATA(video_end_and_seek) {
    if (!has_player()) return;
    // Kurz vor das Ende gespult muss die Wiedergabe mit Ton von selbst enden, nicht zu früh und ohne Fehler.
    MoviePlayer p;
    std::string err;
    if (!p.open(movie_file(game_dir, "oem.wmv"), MovieOpenOptions(), &err)) {
        std::printf("übersprungen: oem.wmv: %s\n", err.c_str());
        if (!missing_component(err)) check(false, "video: oem.wmv öffnen: " + err);
        return;
    }
    const double duration = p.info().duration;
    const double from = duration - 1.5;
    check(p.seek(from) && p.play(), "video: spulen und starten");
    Image img;
    const double start = now_seconds();
    double last_t = -1;
    while (!p.finished() && now_seconds() - start < 6) {
        double t = 0;
        if (p.take_frame(img, &t)) last_t = t;
        sleep_ms(5);
    }
    const double wall = now_seconds() - start;
    const std::string playback_error = p.error();
    p.close();
    char buf[160];
    std::snprintf(buf, sizeof(buf), "video: oem.wmv ab %.2f s endet nach %.2f s, letztes Bild %.2f s", from, wall,
                  last_t);
    check_playback(wall > 1.0 && playback_error.empty(), wall < 3.0 && last_t > duration - 0.2, buf);
}

}  // namespace sacred::test
