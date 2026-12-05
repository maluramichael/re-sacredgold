#pragma once
// Einstellungsdatei der Engine (sacred.ini neben der Exe), eigenes einfaches Format, kein Settings.cfg des
// Originals:
//   # Kommentar (auch ";")
//   schlüssel = wert
// Eine Zeile je Schlüssel, Leerzeichen um "=" egal, unbekannte Schlüssel und kaputte Werte werden
// übergangen (der Vorgabewert bleibt). Geschrieben wird immer die ganze Datei in fester Reihenfolge.
//
// Schlüssel (alle optional):
//   resolution   = 1280x720            Größe des Fensters bzw. des exklusiven Vollbildmodus
//   window       = windowed|borderless|exclusive
//   vsync        = 1|0
//   ui_scale     = auto|<faktor>       Höchstfaktor der Oberfläche (make_ui_scale max_scale), auto = einpassen
//   ui_integer   = 0|1                 Faktor ganzzahlig abrunden (scharfe Pixel)
//   music_volume = 0..100
//   renderer     = auto|d3d9|gdi
#include <string>

#include "gfx/types.h"

namespace sacred {

struct UiSettings {
    int width = 1280;
    int height = 720;
    WindowMode mode = WindowMode::Windowed;
    bool vsync = true;
    float ui_scale = 0;       // 0 = automatisch einpassen, sonst Höchstfaktor
    bool ui_integer = false;
    int music_volume = 80;    // Prozent
    std::string renderer = "auto";

    DisplaySettings display() const {
        DisplaySettings d;
        d.mode = mode;
        d.width = width;
        d.height = height;
        d.vsync = vsync;
        return d;
    }
    bool operator==(const UiSettings& o) const {
        return width == o.width && height == o.height && mode == o.mode && vsync == o.vsync &&
               ui_scale == o.ui_scale && ui_integer == o.ui_integer && music_volume == o.music_volume &&
               renderer == o.renderer;
    }
    bool operator!=(const UiSettings& o) const { return !(*this == o); }
};

// Text der Datei.
std::string format_settings(const UiSettings& s);
// Liest einen Text über die Werte in base (fehlende Schlüssel behalten ihren Wert).
UiSettings parse_settings(const std::string& text, const UiSettings& base = UiSettings());

// false, wenn die Datei fehlt oder nicht lesbar ist (out bleibt dann unverändert).
bool load_settings(const std::string& path, UiSettings* out);
// false, wenn nicht geschrieben werden konnte.
bool save_settings(const std::string& path, const UiSettings& s);

// <Verzeichnis der Exe>\sacred.ini
std::string default_settings_path();

const char* window_mode_key(WindowMode m);

}  // namespace sacred
