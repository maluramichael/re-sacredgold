#pragma once
// sacred.exe, gemeinsame Teile: Optionen, Uhr, Schleife für Prüfansichten.
#include <windows.h>

#include <functional>
#include <string>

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
// bei original_mode=1 in der sacred.ini (-ini <datei> oder die neben der Exe; Autopilot und Schaufenster lesen keine).
// Die eine Stelle, die das entscheidet: main.cpp legt danach das Vfs ohne Mods an, die Sitzung nimmt denselben Wert.
// check_ini: false für Prüfansichten (-preview), die die sacred.ini nicht auswerten; -original gilt dort trotzdem.
bool original_mode_requested(bool check_ini = true);

class Clock {
public:
    Clock() {
        QueryPerformanceFrequency(&freq_);
        QueryPerformanceCounter(&start_);
    }
    double seconds() const {
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        return double(now.QuadPart - start_.QuadPart) / double(freq_.QuadPart);
    }

private:
    LARGE_INTEGER freq_, start_;
};

// Schleife für Prüfansichten, die in ein Image zeichnen: ruft frame(screen, window, dt) je Bild auf und gibt
// das Bild über den Renderer aus (Direct3D 9 oder GDI, display.h: -renderer, -fullscreen, -vsync, Alt+Enter),
// beachtet -quit und -shot (nach -shot-at Sekunden speichern, ohne -quit danach beenden).
// frame gibt false zurück, um zu beenden.
int run_image_view(const Options& opt, const char* title, const std::function<bool(Image&, Window&, double)>& frame);

}  // namespace sacred
