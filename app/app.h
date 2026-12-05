#pragma once
// sacred.exe, gemeinsame Teile: Optionen und Uhr.
#include <windows.h>

#include <string>

namespace sacred {

struct Options {
    std::string data_dir;  // Spielverzeichnis (PAK/, World/, bin/); leer: neben der Exe oder .local/game
    std::string mods_dir;  // Ordner mit load_order.txt; leer: "mods" neben der Exe
    int width = 1280, height = 720;
    double quit_after = 0;  // 0 = nie
    std::string shot_path;  // Bild speichern (BMP) nach shot_at Sekunden
    double shot_at = 1;
    // Prüfansicht Texturen: erste Textur der Seite, Kachelgröße in Pixeln.
    int gallery_start = 0;
    int gallery_tile = 128;
};

Options parse_options();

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

}  // namespace sacred
