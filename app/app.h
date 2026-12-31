#pragma once
// sacred.exe, gemeinsame Teile: Optionen, Uhr, Schleife für Prüfansichten.
#include <functional>
#include <string>

#include "platform/clock.h"

namespace sacred {

struct Image;
class Window;

struct Options {
    std::string data_dir;              // Spielverzeichnis (PAK/, World/, bin/); leer: neben der Exe oder .local/game
    std::string mods_dir;              // Ordner mit load_order.txt; leer: "mods" neben der Exe
    std::string preview = "textures";  // -preview <name>, siehe preview.h
    int width = 1280, height = 720;
    double quit_after = 0;  // 0 = nie
    std::string shot_path;  // Bild speichern (BMP) nach shot_at Sekunden
    double shot_at = 1;
};

Options parse_options();

// Wert hinter einer Option ("-sector 10,20" -> "10,20"), nullptr wenn sie fehlt.
const char* arg_value(const char* flag);
bool arg_flag(const char* flag);

// Läuft die Sitzung im Original-Modus? Ja bei -original, bei Autopilot und Schaufenster (-autopilot, -showcase) und
// bei original_mode=1 in der sacred.ini (-ini <datei> oder die neben der Exe; settings_file_allowed).
// Die eine Stelle, die das entscheidet: main.cpp legt danach das Vfs ohne Mods an, die Sitzung nimmt denselben Wert.
// check_ini: false für Prüfansichten (-preview), die die sacred.ini nicht auswerten; -original gilt dort trotzdem.
bool original_mode_requested(bool check_ini = true);

// Does this run read and write the settings file? settings_file_used (ui/settings.h) for this command line.
bool settings_file_allowed();

class Clock {
public:
    Clock() : start_(high_res_counter()) {}
    double seconds() const { return counter_seconds(start_, high_res_counter(), high_res_frequency()); }

private:
    uint64_t start_;
};

// Schleife für Prüfansichten, die in ein Image zeichnen: ruft frame(screen, window, dt) je Bild auf und gibt
// das Bild über den Renderer aus (Direct3D 9 oder GDI, display.h: -renderer, -fullscreen, -vsync, Alt+Enter),
// beachtet -quit und -shot (nach -shot-at Sekunden speichern, ohne -quit danach beenden).
// frame gibt false zurück, um zu beenden.
int run_image_view(const Options& opt, const char* title, const std::function<bool(Image&, Window&, double)>& frame);

}  // namespace sacred
