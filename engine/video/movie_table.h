#pragma once
// Filme des Originals: Nummern, Dateinamen, wann sie laufen. Ohne Windows-Header, ohne DirectShow.
//
// Belegt an der GOG-Exe 2.28 (docs/module-video.md, "Abfolge im Original"):
//   Namenstabelle 0x9DFED0 (13 Zeiger auf ".\MOVIE\<NAME>.WMV"), Abspieler 0x6A16E0 mit Sprungtabelle
//   0x6A1F48 für die Nummern 1 bis 13, Startaufruf mit Nummer 13 bei 0x816D5E.
// Nummer 11 spielt den Eintrag 12 der Tabelle (EXTROUW) und Nummer 12 den Eintrag 11 (INTROUW), Fälle bei
// 0x6A1EC4 und 0x6A1EA6. Nummer 13 spielt ASCARON.WMV (0x9DFDC8), dann den Verleger (Take2.WMV, falls
// vorhanden, sonst PUBLISHER.WMV, 0x6A1756) und OEM.WMV (Eintrag 0). Fehlt eine Datei, überspringt das
// Original sie still (_access mit Modus 4 vor jedem Film).
#include <string>
#include <vector>

namespace sacred {

// Anlass, zu dem das Original einen Film spielt. Nummer = Argument von 0x6A16E0.
enum class MovieCue : int {
    Intro = 1,              // neues Spiel: Skriptbefehl InfoPlayer Modus 23 (laut OpenSacred), Extras-Menü
    Extro = 2,              // Spielende Ancaria: Skriptbefehl GameEnd (laut OpenSacred), Extras-Menü
    Act1 = 3,               // Kapitelfilme: InfoPlayer Modus 100 bis 103 (laut OpenSacred)
    Act2 = 4,
    Act3 = 5,
    Act4 = 6,
    Act5 = 7,               // act5 bis act8 kennt die Exe, die GOG-Fassung liefert sie nicht
    Act6 = 8,
    Act7 = 9,
    Act8 = 10,
    UnderworldExtro = 11,   // InfoPlayer Modus 25 (laut OpenSacred)
    UnderworldIntro = 12,   // InfoPlayer Modus 24 (laut OpenSacred)
    Startup = 13,           // Programmstart vor dem Hauptmenü: Firmenlogos
};

// Dateinamen (wie in der Exe geschrieben, ohne ".\MOVIE\") eines Anlasses in Abspielreihenfolge.
// Startup liefert ASCARON.WMV, Take2.WMV, PUBLISHER.WMV, OEM.WMV; von Take2 und PUBLISHER spielt das
// Original nur die erste vorhandene (movie_paths löst das auf). Leer für unbekannte Nummern.
std::vector<std::string> movie_names(MovieCue cue);

// Wie movie_names, aber als vorhandene Dateien unter dem Spielverzeichnis (oder einer Mod-Wurzel):
// find(rel) bekommt "movie/<name>" und gibt den vollen Pfad oder leer zurück. Fehlende Dateien
// fallen still weg wie im Original.
template <typename Finder>
std::vector<std::string> movie_paths(MovieCue cue, const Finder& find) {
    std::vector<std::string> out;
    bool publisher_done = false;
    for (const std::string& name : movie_names(cue)) {
        const bool publisher = name == "Take2.WMV" || name == "PUBLISHER.WMV";
        if (publisher && publisher_done) continue;
        const std::string path = find("movie/" + name);
        if (path.empty()) continue;
        if (publisher) publisher_done = true;
        out.push_back(path);
    }
    return out;
}

// Einstellung "Intro-Filme überspringen": streicht die Anlässe, die ein Intro sind (Firmenlogos beim Start, Intro
// und Unterwelt-Intro beim neuen Spiel); Kapitelfilme und Abspänne bleiben. Filme, die der Spieler im Menü Extras
// selbst wählt, filtert der Aufrufer nicht.
inline std::vector<int> without_intro_cues(const std::vector<int>& cues) {
    std::vector<int> out;
    for (int c : cues)
        if (c != int(MovieCue::Startup) && c != int(MovieCue::Intro) && c != int(MovieCue::UnderworldIntro))
            out.push_back(c);
    return out;
}

// Die zehn Filme der GOG-Fassung 2.28 (Dateinamen wie auf der Platte), mit den an den Dateien
// gemessenen Werten (ffprobe 7.1.1, 05.12.2026). Grundlage für Tests und die Prüfansicht.
struct ShippedMovie {
    const char* file;        // unter movie/
    double duration;         // Sekunden laut ASF-Kopf
    int fps;                 // Bildrate des Videostroms
    int audio_rate;          // Abtastrate des Tons
    bool wma_pro;            // Ton WMA Pro (Formatkennung 0x0162) statt WMA 2 (0x0161)
    MovieCue cue;            // Anlass im Original
};
const std::vector<ShippedMovie>& shipped_movies();

// Sucht einen Film nach Namen ohne Rücksicht auf Groß-/Kleinschreibung, mit oder ohne ".wmv".
// nullptr, wenn der Name keiner der zehn ist.
const ShippedMovie* find_shipped_movie(const std::string& name);

}  // namespace sacred
