#include "video/movie_table.h"

#include <cctype>

namespace sacred {

std::vector<std::string> movie_names(MovieCue cue) {
    // Tabelle 0x9DFED0, Eintrag k = Zeiger auf ".\MOVIE\<name>"; Fall n der Sprungtabelle 0x6A1F48 liest
    // Eintrag n, außer n = 11 (Eintrag 12) und n = 12 (Eintrag 11).
    static const char* const kTable[13] = {
        "OEM.WMV",  "INTRO.WMV", "EXTRO.WMV", "act1.WMV", "act2.WMV",    "act3.WMV",    "act4.WMV",
        "act5.WMV", "act6.WMV",  "act7.WMV",  "act8.WMV", "INTROUW.WMV", "EXTROUW.WMV",
    };
    const int n = static_cast<int>(cue);
    if (n == 13) return {"ASCARON.WMV", "Take2.WMV", "PUBLISHER.WMV", kTable[0]};
    if (n == 11) return {kTable[12]};
    if (n == 12) return {kTable[11]};
    if (n >= 1 && n <= 10) return {kTable[n]};
    return {};
}

const std::vector<ShippedMovie>& shipped_movies() {
    // Dauer, Bildrate und Ton aus ffprobe (docs/module-video.md, "Befund der Dateien").
    static const std::vector<ShippedMovie> kMovies = {
        {"ascaron.wmv", 13.080, 25, 44100, false, MovieCue::Startup},
        {"oem.wmv", 8.033, 30, 44100, false, MovieCue::Startup},
        {"Intro.wmv", 143.260, 25, 44100, false, MovieCue::Intro},
        {"act1.wmv", 13.879, 25, 44100, false, MovieCue::Act1},
        {"act2.wmv", 23.640, 25, 44100, true, MovieCue::Act2},
        {"act3.wmv", 26.600, 25, 44100, true, MovieCue::Act3},
        {"act4.wmv", 27.280, 25, 44100, true, MovieCue::Act4},
        {"Extro.wmv", 113.940, 25, 44100, false, MovieCue::Extro},
        {"introuw.wmv", 69.800, 25, 48000, true, MovieCue::UnderworldIntro},
        {"extrouw.wmv", 34.279, 25, 48000, true, MovieCue::UnderworldExtro},
    };
    return kMovies;
}

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

}  // namespace

const ShippedMovie* find_shipped_movie(const std::string& name) {
    std::string n = lower(name);
    if (n.size() < 4 || n.compare(n.size() - 4, 4, ".wmv") != 0) n += ".wmv";
    for (const ShippedMovie& m : shipped_movies())
        if (lower(m.file) == n) return &m;
    return nullptr;
}

}  // namespace sacred
